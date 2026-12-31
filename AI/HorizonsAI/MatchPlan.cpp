/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MatchPlan.h"
#include "GuardForecast.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "Strategy.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/pathfinder/NewHorizonsMovement.h"
#include "../../lib/tournament/Tournament.h"
#include <cmath>

namespace horizons
{
std::optional<MatchPlan> MatchPlan::read(const CCallback & cb)
{
	const auto * match = cb.getTournament();
	const auto player = cb.getPlayerID();
	const auto next = match && player && match->isSide(*player) ? match->nextFightDay() : std::nullopt;
	if(!next)
		return std::nullopt;
	MatchPlan plan;
	plan.today = cb.getCalendar().getCurrentDay();
	plan.fightDay = std::max(*next, plan.today + 1);
	plan.lastDay = std::max(match->getDays().back(), plan.fightDay);
	plan.rival = match->rivalOf(*player);
	plan.heroReturns = match->heroesReturn();
	plan.level = &playLevel(cb);
	plan.ahead = match->wins(*player) > match->wins(plan.rival);
	return plan;
}

double MatchPlan::acceptRatio(double army, bool rivalHero) const
{
	const auto & settings = adventureSettings().tournament;
	double limit = rivalHero ? level->tournamentRivalRatio : level->tournamentGuardRatio;
	if(ahead)
		limit = std::min(limit, rivalHero ? settings.ahead.rivalRatio : settings.ahead.guardRatio);
	if(rivalHero)
		return limit;
	if(heroReturns)
		return std::min(limit, daysToFight() <= settings.returnDays ? settings.returnRatioBeforeFight : settings.returnRatio);
	return army < settings.smallArmy ? std::min(limit, settings.smallArmyRatio) : limit;
}

double MatchPlan::caution() const
{
	const auto & settings = adventureSettings().tournament;
	return ahead ? settings.ahead.reachMargin : settings.reachMargin;
}

double MatchPlan::payoff(double days) const
{
	return days > 0 ? std::min(1.0, daysToLastFight() / days) : 1;
}

double MatchPlan::weigh(MapObjectID type) const
{
	const auto & settings = adventureSettings();
	return settings.tournament.growth.contains(type) ? settings.tournament.growthWeight
		: settings.tournament.income.contains(type) ? payoff(settings.goals.horizonDays) : 1;
}

bool MatchPlan::holdsRivalHero(CCallback & cb, const CGObjectInstance & place) const
{
	if(place.getOwner() != rival)
		return false;
	if(place.ID == Obj::HERO)
		return true;
	if(place.ID != Obj::TOWN)
		return false;
	const auto visitors = cb.getVisitableObjs(place.visitablePos(), false);
	return std::ranges::any_of(visitors, [this](const CGObjectInstance * visitor) { return visitor->ID == Obj::HERO && visitor->getOwner() == rival; });
}

bool MatchPlan::troopsFirst() const
{
	return daysToFight() <= adventureSettings().tournament.troopDays;
}

bool MatchPlan::hallPays() const
{
	return daysToLastFight() > adventureSettings().tournament.hallDays;
}

int MatchPlan::buildingPriority(BuildingID id, bool towardsHall, int usual) const
{
	// Nobody is hired, and a hall that does not pay before the last fight is worth nothing.
	constexpr int last = 10;
	const bool hall = id == BuildingID::TOWN_HALL || id == BuildingID::CITY_HALL || id == BuildingID::CAPITOL;
	return !towardsHall && (id == BuildingID::TAVERN || (hall && !hallPays())) ? last : usual;
}

namespace
{
constexpr double usualDetour = 1.4;

/// Days between two places, by the straight line and what a way over land usually adds to it.
double daysBetween(const int3 & from, const int3 & to, double detour = usualDetour)
{
	return detour * std::sqrt(static_cast<double>(from.dist2dSQ(to))) * newHorizonsMovement::ORTHOGONAL_STEP_COST / newHorizonsMovement::BASE_DAILY_MOVEMENT;
}

struct Depot
{
	const CGTownInstance * town = nullptr;
	double gain = 0; ///< share of its strength the hero's army gains there
	double days = 0; ///< from where the hero stands
};

/// Days for the round of all depots, always on to the nearest one; that order is left in `depots`.
double planRound(std::vector<Depot> & depots)
{
	double total = 0;
	for(auto next = depots.begin(); next != depots.end(); ++next)
	{
		const auto way = [&](const Depot & depot)
		{
			return next == depots.begin() ? depot.days : daysBetween(std::prev(next)->town->visitablePos(), depot.town->visitablePos());
		};
		const auto nearest = std::ranges::min_element(next, depots.end(), {}, way);
		total += way(*nearest);
		std::iter_swap(next, nearest);
	}
	return total;
}

bool lacksSpellPoints(const CGHeroInstance & hero, int nights)
{
	const int limit = hero.manaLimit();
	const int expected = hero.getNormalSpellPoints() + nights * std::max(0, static_cast<int>(hero.manaRegain()));
	return limit - expected > adventureSettings().tournament.spellPointShare * limit;
}
}

std::optional<MatchPlan::Stop> MatchPlan::muster(CCallback & cb, const CGHeroInstance & hero, const Strategy & strategy, std::optional<int3> errand) const
{
	const auto & settings = adventureSettings().tournament;
	const auto * station = hero.getVisitedTown();
	std::vector<Depot> depots;
	std::optional<Depot> guild;
	for(const auto * town : cb.getTownsInfo())
	{
		const bool here = town == station;
		// What waits where the hero stands is taken by the town's own decisions.
		const double gain = here ? 0 : strategy.refitGain(cb, *town, hero) / std::max(1.0, fieldStrength(hero));
		const bool urgent = gain > 0 && gain >= level->urgentShare;
		const double limit = urgent ? daysToLastFight() : daysToFight();
		const double days = here ? 0 : strategy.daysTo(cb, hero, town->visitablePos(), limit);
		if(days >= limit)
			continue;
		if(urgent)
			return Stop{town};
		if(town->hasBuilt(BuildingID::MAGES_GUILD_1) && (!guild || days < guild->days))
			guild = Depot{town, 0, days};
		if(gain > 0 && gain >= settings.troopShare)
			depots.push_back({town, gain, days});
	}
	double round = planRound(depots);
	while(depots.size() > 1 && round > daysToFight())
	{
		depots.erase(std::ranges::min_element(depots, {}, &Depot::gain));
		round = planRound(depots);
	}
	if(!depots.empty())
	{
		const Stop first{depots.front().town};
		if(daysToFight() - round <= settings.spareDays)
			return first;
		if(!errand)
			return std::nullopt;
		// An errand from which the hero would come back too late has to wait. The way back winds as much as the way from here.
		const double away = strategy.daysTo(cb, hero, *errand, daysToFight());
		for(auto & depot : depots)
		{
			const auto place = depot.town->visitablePos();
			depot.days = daysBetween(*errand, place, std::max(usualDetour, depot.days / std::max(0.1, daysBetween(hero.visitablePos(), place, 1))));
		}
		return away + planRound(depots) > daysToFight() ? std::optional(first) : std::nullopt;
	}
	// A night in a town with a Mage Guild restores all spell points.
	if(!guild || !lacksSpellPoints(hero, daysToFight()) || daysToFight() - guild->days > 1)
		return std::nullopt;
	return Stop{guild->town, guild->town == station};
}

void MatchPlan::report(CCallback & cb, const Strategy & strategy) const
{
	if(!logAi->isDebugEnabled())
		return;
	const auto * match = cb.getTournament();
	const auto player = *cb.getPlayerID();
	for(const auto * hero : cb.getHeroesInfo())
	{
		double waiting = 0;
		for(const auto * town : cb.getTownsInfo())
			waiting += strategy.refitGain(cb, *town, *hero);
		logAi->debug("HorizonsAI tournament player %s day %d fight %d last %d score %d:%d hero %d level %d army %.0f power %.0f waiting %.0f spellpoints %d of %d towns %d",
			player.toString(), today, fightDay, lastDay, match->wins(player), match->wins(rival), hero->id.getNum(), static_cast<int>(hero->level),
			fieldStrength(*hero), fieldPower(*hero), waiting, hero->getNormalSpellPoints(), hero->manaLimit(), cb.howManyTowns());
	}
}
}
