/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Strategy.h"
#include "AdventurePlanner.h"
#include "ArmyRefit.h"
#include "GuardForecast.h"
#include "Regions.h"
#include "Reinforcements.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/IObjectInterface.h"
#include "../../lib/mapObjects/Quest.h"
#include <boost/format.hpp>
#include <cmath>

namespace horizons
{
bool governorAtHome(const CGHeroInstance & hero)
{
	const auto * town = hero.getVisitedTown();
	return town && newHorizonsEstates::stewardedTown(hero) == town;
}

bool keepsHome(CCallback & cb, const CGHeroInstance & hero)
{
	return governorAtHome(hero) && !cb.getGovernorProject(hero.getVisitedTown()->id).empty();
}

double requiredPower(double expected, double largest, double margin, double expectedMargin)
{
	return std::max(margin * largest, expectedMargin * expected);
}

double townWorth(CCallback & cb, const CGObjectInstance & town)
{
	const auto & settings = adventureSettings().goals;
	InfoAboutTown info;
	const bool inside = cb.getTownInfo(&town, info) && info.details;
	const double gold = inside ? info.details->goldIncome : settings.townDailyGold;
	return settings.horizonDays * (gold + settings.townWeeklyTroops / 7);
}

std::string reason(const Goal & goal)
{
	switch(goal.status)
	{
	case Goal::Status::ACCEPTED: return "accepted";
	case Goal::Status::SHORT_OF_POWER: return "short-of-power";
	case Goal::Status::NEEDS_KEY: return goal.awaited < 0 ? "needs-quest" : "needs-key";
	case Goal::Status::BEHIND_BLOCKER: return "behind-blocker";
	case Goal::Status::NEEDS_BOAT: return "needs-boat";
	case Goal::Status::NO_ROUTE: return "no-route";
	}
	return "unknown";
}

std::string describe(const Goal & goal)
{
	const char * kind = goal.kind == Goal::Kind::TAKE_TOWN ? "take-town" : goal.kind == Goal::Kind::HOLD_TOWN ? "hold-town"
		: goal.kind == Goal::Kind::DEFEAT_HERO ? "defeat-hero" : "open-blocker";
	const auto text = boost::str(boost::format("%s %d at %s worth %.0f needs %.0f holds %.0f carrier %d awaits %d: %s")
		% kind % goal.target.getNum() % goal.tile.toString() % goal.value % goal.required % goal.held % goal.carrier.getNum() % goal.awaited % reason(goal));
	return goal.status != Goal::Status::NEEDS_KEY || goal.awaited < 0 ? text : text + (goal.key.isValid() ? ", tent at " + goal.key.toString() : ", tent not seen");
}

bool Strategy::within(const Goal & goal, double power)
{
	return goal.kind != Goal::Kind::HOLD_TOWN && (goal.status == Goal::Status::ACCEPTED || goal.status == Goal::Status::SHORT_OF_POWER) && power >= goal.required;
}

const Goal * Strategy::goalFor(ObjectInstanceID target) const
{
	const auto found = std::ranges::find(wanted, target, &Goal::target);
	return found == wanted.end() ? nullptr : &*found;
}

bool Strategy::shortOfPower() const
{
	return std::ranges::any_of(wanted, [](const Goal & goal) { return goal.status == Goal::Status::SHORT_OF_POWER; });
}

bool Strategy::knowsTown() const
{
	return std::ranges::any_of(wanted, [](const Goal & goal) { return goal.kind == Goal::Kind::TAKE_TOWN; });
}

bool Strategy::affords(CCallback & cb, const ResourceSet & price) const
{
	auto cost = price;
	cost[GameResID::GOLD] += savings;
	return cb.getResourceAmount().canAfford(cost);
}

double Strategy::experienceWorth(const CGHeroInstance & hero) const
{
	const auto & settings = adventureSettings();
	return settings.experiencePoint * (hero.id == leading ? 1 : settings.escortExperience) * (tournament ? settings.tournament.growthWeight : 1);
}

double Strategy::acceptRatio(CCallback & cb, double army) const
{
	return tournament ? tournament->acceptRatio(army, false) : playLevel(cb).acceptRatio;
}

double Strategy::acceptRatio(CCallback & cb, double army, const CGObjectInstance & place) const
{
	const double usual = tournament ? tournament->acceptRatio(army, tournament->holdsRivalHero(cb, place)) : playLevel(cb).acceptRatio;
	const bool players = place.getOwner().isValidPlayer() && (place.ID == Obj::HERO || place.ID == Obj::TOWN);
	return players ? std::min(usual, playLevel(cb).playerRatio) : usual;
}

double Strategy::troopLimit() const
{
	return tournament ? adventureSettings().tournament.troopLimit : 6000;
}

bool Strategy::commands(const CGHeroInstance & hero) const
{
	return hero.id == leading || hero.id == strong || hero.id == second;
}

void Strategy::appointSecond(CCallback & cb, const std::vector<const CGHeroInstance *> & heroes)
{
	second = ObjectInstanceID::NONE;
	const auto * strongest = cb.getHero(strong);
	if(!strongest || leading != strong)
		return;
	double reserve = 0;
	for(const auto * town : cb.getTownsInfo())
		if(!town->getGarrisonHero())
			reserve += static_cast<double>(town->getArmyStrength());
	const CGHeroInstance * best = nullptr;
	for(const auto * hero : heroes)
		if(!hero->isGarrisoned() && hero != strongest && (!best || poolsInto(*best, *hero)))
			best = hero;
	// Its own army counts, so that it does not lose the command by taking the troops over.
	const double share = playLevel(cb).secondArmy;
	if(best && share > 0 && reserve + fieldStrength(*best) >= share * fieldStrength(*strongest))
		second = best->id;
}

double Strategy::troopRoom(CCallback & cb, const CGHeroInstance & hero) const
{
	const auto * strongest = cb.getHero(strong);
	if(!strongest || commands(hero))
		return std::numeric_limits<double>::max();
	const auto & settings = adventureSettings().heroes;
	return std::max(settings.escortTroops, settings.escortArmy * fieldStrength(*strongest)) - fieldStrength(hero);
}

double Strategy::stationWorth(CCallback & cb, const CGHeroInstance & hero, const CGTownInstance & town) const
{
	const double room = troopRoom(cb, hero);
	if(room >= 0 || town.getGarrisonHero() || danger.exposes(town, 2))
		return 0;
	return std::min(6000.0, -room * adventureSettings().heroes.stationShare);
}

double Strategy::caution(const CGHeroInstance & hero) const
{
	const auto & safety = adventureSettings().safety;
	if(tournament)
		return tournament->caution();
	return commands(hero) ? safety.reachMargin : safety.escortReach;
}

double Strategy::leadWorth(const int3 & tile, int sight) const
{
	double result = 0;
	for(const auto & [edge, worth] : leads)
		if(edge.z == tile.z && std::max(std::abs(edge.x - tile.x), std::abs(edge.y - tile.y)) <= sight)
			result = std::max(result, worth);
	return result;
}

double Strategy::keyWorth(const CGObjectInstance & tent) const
{
	const auto found = keys.find(tent.subID.getNum());
	return found == keys.end() ? 0 : found->second;
}

double Strategy::conquestWorth(CCallback & cb, const CGObjectInstance & town) const
{
	double worth = townWorth(cb, town);
	if(tournament)
		worth = worth * tournament->payoff(adventureSettings().goals.horizonDays) + (tournament->isRival(town.getOwner()) ? adventureSettings().tournament.rivalTown : 0);
	const auto * strongest = cb.getHero(strong);
	const double own = strongest ? fieldPower(*strongest) : 0;
	const double theirs = danger.strongestOf(town.getOwner());
	if(!town.getOwner().isValidPlayer() || own <= theirs)
		return worth;
	return worth * (1 + adventureSettings().attacks.weakOwnerBonus * (1 - theirs / own));
}

double Strategy::threatWorth(CCallback & cb, ObjectInstanceID enemy) const
{
	double worth = 0;
	for(const auto & [town, invasion] : danger.invasions())
		if(const auto * own = cb.getObj(town, false); own && invasion.attackers.contains(enemy))
			worth += adventureSettings().attacks.threatShare * townWorth(cb, *own);
	return worth;
}

double Strategy::passageWorth(const CGHeroInstance & hero, const Voyage & voyage) const
{
	return commands(hero) ? voyage.worth : adventureSettings().boats.escortShare * voyage.scouting;
}

double Strategy::boardingWorth(const CGHeroInstance & hero, ObjectInstanceID boat) const
{
	const auto found = std::ranges::find(crossings, boat, &Voyage::boat);
	return found == crossings.end() || ((found->crewed || found->reserved) && !commands(hero)) ? 0 : passageWorth(hero, *found);
}

double Strategy::landingCost(const CGHeroInstance & hero, const int3 & shore) const
{
	const auto here = hero.visitablePos();
	if(!hero.inBoat() || !known.contains(here) || !known.contains(shore) || !beachhead[known.index(shore)])
		return 0;
	const auto found = std::ranges::find_if(crossings, [&](const Voyage & voyage) { return voyage.water[known.index(here)]; });
	return found == crossings.end() ? 0 : passageWorth(hero, *found);
}

double Strategy::boatWorth(CCallback & cb, const CGHeroInstance & hero, ObjectInstanceID yard) const
{
	const auto found = std::ranges::find(crossings, yard, &Voyage::yard);
	const auto * shipyard = found == crossings.end() || found->boat != ObjectInstanceID::NONE || !found->built
		|| ((found->crewed || found->reserved) && !commands(hero)) ? nullptr : yardAt(cb, yard);
	if(!shipyard)
		return 0;
	ResourceSet price;
	shipyard->getBoatCost(price);
	// The army idle at the shore costs more than the purchase the player is saving for.
	const bool payable = commands(hero) ? cb.getResourceAmount().canAfford(price) : affords(cb, price);
	return payable ? std::max(0.0, passageWorth(hero, *found) - adventureSettings().heroes.goldWorth * price[GameResID::GOLD]) : 0;
}

const Goal * Strategy::obstacle() const
{
	const auto found = std::ranges::find_if(wanted, [](const Goal & goal) { return goal.status != Goal::Status::ACCEPTED; });
	return found == wanted.end() ? nullptr : &*found;
}

namespace
{
bool friendly(CCallback & cb, const CGObjectInstance & object)
{
	return object.getOwner().isValidPlayer()
		&& cb.getPlayerRelations(object.getOwner(), *cb.getPlayerID()) != PlayerRelations::ENEMIES;
}

/// What each area holds for the player, whoever collects it.
std::vector<double> areaWorth(CCallback & cb, const Regions & regions, const std::vector<const CGObjectInstance *> & visible, const Strategy & strategy)
{
	const auto & settings = adventureSettings();
	std::vector<double> worth(regions.areas().size());
	for(const auto * object : visible)
	{
		const int area = regions.areaAt(object->visitablePos());
		// Armies move on, and a blocker is worth what it opens, not itself.
		if(area < 0 || object->ID == Obj::HERO || object->ID == Obj::MONSTER || object->ID == Obj::GARRISON
			|| object->ID == Obj::GARRISON2 || friendly(cb, *object))
			continue;
		worth[area] += object->ID == Obj::TOWN ? townWorth(cb, *object) : settings.rewardFor(*object, *cb.getPlayerID()) * strategy.weigh(object->ID);
	}
	for(size_t area = 0; area < worth.size(); ++area)
		worth[area] += std::min(settings.goals.unexploredLimit, settings.goals.unexploredTile * regions.areas()[area].frontier);
	return worth;
}

double exitWorth(const Regions & regions, const std::vector<double> & worth, int exit)
{
	const double share = adventureSettings().goals.beyondShare;
	double result = 0;
	for(const auto & [area, depth] : regions.beyond(exit))
		result += area == exit ? worth[area] : worth[area] * std::pow(share, 1 + depth);
	return result;
}

/// The colour of the tent that opens a lock, or nothing for another kind of quest.
std::optional<int> keyOf(const CGObjectInstance & lock)
{
	const auto * source = dynamic_cast<const QuestSource *>(&lock);
	const auto * quest = source ? source->getActiveQuest() : nullptr;
	if(!quest || quest->mission.requiredKeys.empty())
		return std::nullopt;
	return quest->mission.requiredKeys.front().getNum();
}

std::optional<Attacker> attackerWith(const CGHeroInstance * carrier)
{
	return carrier ? std::optional<Attacker>(std::in_place, *carrier) : std::nullopt;
}

void demand(CCallback & cb, Goal & goal, const CGObjectInstance & object, const std::optional<Attacker> & carrier, double power, bool patient, const Strategy & strategy)
{
	if(!carrier)
	{
		goal.status = Goal::Status::SHORT_OF_POWER;
		goal.required = 1;
		return;
	}
	const auto guard = assessOpposition(object, *carrier, cb);
	const auto & settings = adventureSettings().goals;
	const double cautious = requiredPower(guard.expected, guard.largest, settings.powerMargin, settings.expectedMargin);
	goal.required = patient ? settings.expectedMargin * guard.expected : cautious;
	goal.overdue = patient && power < cautious;
	// What the planner refuses as too close a fight, the goal does not accept either.
	goal.required = std::max(goal.required, (strategy.match() ? std::max(guard.expected, guard.risk) : guard.expected)
		/ std::max(0.01, strategy.acceptRatio(cb, fieldStrength(carrier->hero), object)));
	goal.carrier = carrier->hero.id;
	goal.held = power;
	goal.status = goal.held >= goal.required ? Goal::Status::ACCEPTED : Goal::Status::SHORT_OF_POWER;
}
}

/// The map can keep two lands apart for good, as the random maps without contact between the sides do. The
/// barriers and the ground never change, so each town is looked at once.
bool Strategy::outOfReach(CCallback & cb, const CGObjectInstance & town)
{
	if(const auto known = sealedTowns.find(town.id); known != sealedTowns.end())
		return known->second;
	const auto towns = cb.getTownsInfo();
	const auto heroes = cb.getHeroesInfo();
	if(towns.empty() && heroes.empty())
		return false;
	const int3 own = towns.empty() ? heroes.front()->visitablePos() : towns.front()->visitablePos();
	return sealedTowns[town.id] = cb.areSealedApart(own, town.visitablePos());
}

/// A town seen without a known way to it stands somewhere behind the fog. It makes the nearest edge
/// worth exploring, or the land behind the nearest blocker worth opening.
void Strategy::followLeads(CCallback & cb, const Regions & regions, const std::vector<const CGObjectInstance *> & visible, std::vector<double> & worth)
{
	const auto & settings = adventureSettings().goals;
	leads.clear();
	for(const auto * object : visible)
	{
		if(object->ID != Obj::TOWN || friendly(cb, *object))
			continue;
		const auto lead = regions.leadTo(known, object->visitablePos(), settings.leadSteps);
		const double share = settings.leadShare * townWorth(cb, *object);
		if(!lead)
		{
			if(const auto shore = Regions::leadToWater(known, object->visitablePos(), settings.leadSteps))
				leads[shore->tile] = std::max(leads[shore->tile], share);
			continue;
		}
		if(lead->steps == 0 || outOfReach(cb, *object))
			continue;
		if(regions.areas()[lead->area].reached)
			leads[lead->tile] = std::max(leads[lead->tile], share);
		else
			worth[lead->area] += share;
	}
}

/// What the locks at the edge of the reached land keep shut makes the land with their tents worth opening.
void Strategy::priceKeys(CCallback & cb, const Regions & regions, const std::vector<const CGObjectInstance *> & visible, std::vector<double> & worth)
{
	keys.clear();
	const auto * player = cb.getPlayerState(*cb.getPlayerID());
	for(const int exit : regions.exits())
	{
		const auto * lock = cb.getObj(regions.areas()[exit].blocker, false);
		const auto key = lock ? keyOf(*lock) : std::nullopt;
		if(key && !player->wasKeymasterVisited(MapObjectSubID(*key)))
			keys[*key] = std::max(keys[*key], exitWorth(regions, worth, exit));
	}
	for(const auto * tent : visible)
		if(const int area = tent->ID == Obj::KEYMASTER ? regions.areaAt(tent->visitablePos()) : -1; area >= 0)
			worth[area] += keyWorth(*tent);
}

void Strategy::planCrossings(CCallback & cb, const Regions & regions, std::vector<double> & worth, const CGHeroInstance * carrier, double power)
{
	std::vector<int3> starts;
	for(const auto * town : cb.getTownsInfo())
		starts.push_back(town->visitablePos());
	if(carrier)
		starts.push_back(carrier->visitablePos());
	const auto attacker = attackerWith(carrier);
	Expedition army{regions.walkable(starts), [&](ObjectInstanceID id)
	{
		const auto * blocker = cb.getObj(id, false);
		if(!blocker || !carrier)
			return false;
		if(const auto key = keyOf(*blocker))
			return cb.getPlayerState(*cb.getPlayerID())->wasKeymasterVisited(MapObjectSubID(*key));
		return blocker->ID != Obj::QUEST_GUARD && power >= adventureSettings().goals.expectedMargin * assessOpposition(*blocker, *attacker, cb).expected;
	}};
	crossings = planVoyages(cb, known, regions, worth, leads, army);
	// A guard in front of a yard keeps the sea shut, unless another yard leads there already.
	std::map<int,double> seas;
	for(const auto & voyage : crossings)
		if(voyage.shut >= 0 && std::ranges::none_of(crossings, [&](const Voyage & other) { return other.shut < 0 && other.water[known.index(voyage.launch)]; }))
			seas[voyage.shut] = std::max(seas[voyage.shut], voyage.worth);
	for(const auto & [area, value] : seas)
		worth[area] += value;
	std::erase_if(crossings, [](const Voyage & voyage) { return voyage.shut >= 0; });
	if(carrier && !carrier->inBoat())
		for(auto & voyage : crossings)
			voyage.reserved = voyage.worth > 0 && carrier->visitablePos().z == voyage.launch.z
				&& carrier->visitablePos().dist2d(voyage.launch) <= adventureSettings().boats.reserved;
	beachhead.assign(known.tiles.size(), false);
	if(crossings.empty())
		return;
	int3 tile;
	for(tile.z = 0; tile.z < known.size.z; ++tile.z)
		for(tile.y = 0; tile.y < known.size.y; ++tile.y)
			for(tile.x = 0; tile.x < known.size.x; ++tile.x)
				if(const int area = regions.areaAt(tile); area >= 0)
					beachhead[known.index(tile)] = army.reached[area];
}

/// An army at the limit of its hero's command stops growing, so waiting on stops helping.
bool Strategy::overdue(CCallback & cb, ObjectInstanceID target) const
{
	const auto past = refused.find(target);
	return past != refused.end() && cb.getCalendar().getCurrentDay() - past->second.since >= adventureSettings().goals.patienceDays;
}

void Strategy::reconsider(CCallback & cb)
{
	tournament = MatchPlan::read(cb);
	const auto player = *cb.getPlayerID();
	const auto heroes = cb.getHeroesInfo();
	std::vector<int3> starts;
	const CGHeroInstance * carrier = nullptr;
	double power = 0;
	for(const auto * hero : heroes)
	{
		starts.push_back(hero->visitablePos());
		if(hero->isGarrisoned())
			continue;
		if(const double own = fieldPower(*hero); !carrier || own > power)
		{
			carrier = hero;
			power = own;
		}
	}
	for(const auto * town : cb.getTownsInfo())
		starts.push_back(town->visitablePos());
	strong = carrier ? carrier->id : ObjectInstanceID::NONE;
	leading = strong;
	for(const auto * hero : heroes)
		if(!hero->isGarrisoned())
			if(const auto * leader = cb.getHero(leading); hero != leader && poolsInto(*leader, *hero))
				leading = hero->id;
	appointSecond(cb, heroes);
	known = readKnownMap(cb);
	const Regions regions(known, starts);
	const auto visible = cb.getAllVisitableObjs();
	auto worth = areaWorth(cb, regions, visible, *this);
	followLeads(cb, regions, visible, worth);
	priceKeys(cb, regions, visible, worth);
	planCrossings(cb, regions, worth, carrier, power);

	enemies = Threats::enemyOutlook(cb);
	danger.reconsider(cb, known);

	wanted.clear();
	const auto attacker = attackerWith(carrier);
	std::map<int,ObjectInstanceID> wayTo; // area behind an exit -> the most valuable exit that leads there
	std::map<int,double> wayWorth;
	for(const int exit : regions.exits())
	{
		const auto * blocker = cb.getObj(regions.areas()[exit].blocker, false);
		if(!blocker)
			continue;
		Goal goal;
		goal.target = blocker->id;
		goal.tile = blocker->visitablePos();
		goal.value = exitWorth(regions, worth, exit);
		if(blocker->ID == Obj::BORDERGUARD || blocker->ID == Obj::BORDER_GATE || blocker->ID == Obj::QUEST_GUARD)
		{
			const auto key = keyOf(*blocker);
			const bool open = key && cb.getPlayerState(player)->wasKeymasterVisited(MapObjectSubID(*key));
			goal.awaited = key.value_or(-1);
			goal.status = open ? Goal::Status::ACCEPTED : Goal::Status::NEEDS_KEY;
			for(const auto * tent : visible)
				if(key && tent->ID == Obj::KEYMASTER && tent->subID.getNum() == *key)
					goal.key = tent->visitablePos();
		}
		else
			demand(cb, goal, *blocker, attacker, power, overdue(cb, goal.target), *this);
		for(const auto & [area, depth] : regions.beyond(exit))
			if(const auto known = wayWorth.find(area); known == wayWorth.end() || known->second < goal.value)
			{
				wayWorth[area] = goal.value;
				wayTo[area] = goal.target;
			}
		wanted.push_back(goal);
	}
	for(const auto * object : visible)
	{
		if(object->ID != Obj::TOWN || friendly(cb, *object) || outOfReach(cb, *object))
			continue;
		Goal goal;
		goal.kind = Goal::Kind::TAKE_TOWN;
		goal.target = object->id;
		goal.tile = object->visitablePos();
		goal.value = conquestWorth(cb, *object);
		const int area = regions.areaAt(goal.tile);
		demand(cb, goal, *object, attacker, power, overdue(cb, goal.target), *this);
		if(area >= 0 && !regions.areas()[area].reached)
		{
			const auto way = wayTo.find(area);
			goal.status = way == wayTo.end() ? Goal::Status::NO_ROUTE : Goal::Status::BEHIND_BLOCKER;
			goal.awaited = way == wayTo.end() ? -1 : way->second.getNum();
			const auto boat = std::ranges::find_if(crossings, [&](const Voyage & voyage) { return voyage.coasts.contains(area); });
			if(way == wayTo.end() && boat != crossings.end())
			{
				goal.status = Goal::Status::NEEDS_BOAT;
				goal.awaited = boat->yard.getNum();
			}
		}
		else if(area < 0)
			goal.status = Goal::Status::NO_ROUTE;
		wanted.push_back(goal);
	}
	planDefence(cb);
	planGathering(cb);
	remember(cb);
}

void Strategy::watch(CCallback & cb)
{
	if(auto now = Threats::enemyOutlook(cb); now != enemies)
	{
		enemies = std::move(now);
		known = readKnownMap(cb);
		danger.reconsider(cb, known);
	}
	else if(danger.townOutlook(cb) != towns)
		danger.reviewTowns(cb);
	else
		return;
	planDefence(cb);
	remember(cb);
}

void Strategy::planDefence(CCallback & cb)
{
	towns = danger.townOutlook(cb);
	std::erase_if(wanted, [](const Goal & goal) { return goal.kind == Goal::Kind::HOLD_TOWN || goal.kind == Goal::Kind::DEFEAT_HERO; });
	std::set<ObjectInstanceID> attackers;
	for(const auto & [id, invasion] : danger.invasions())
	{
		const auto * town = cb.getTown(id);
		Goal goal;
		goal.kind = Goal::Kind::HOLD_TOWN;
		goal.target = id;
		goal.tile = town->visitablePos();
		goal.value = invasion.priority;
		goal.required = invasion.strength;
		goal.carrier = invasion.defender;
		const auto * defender = cb.getHero(invasion.defender);
		goal.held = Threats::heldPower(*town, defender ? fieldPower(*defender) : 0);
		goal.status = defender ? Goal::Status::ACCEPTED : Goal::Status::SHORT_OF_POWER;
		wanted.push_back(goal);
		attackers.insert(invasion.attackers.begin(), invasion.attackers.end());
	}
	const auto * strongest = cb.getHero(strong);
	for(const auto & id : attackers)
		if(const auto * enemy = cb.getObj(id, false); enemy && cb.isVisible(enemy->visitablePos()))
		{
			Goal goal;
			goal.kind = Goal::Kind::DEFEAT_HERO;
			goal.target = id;
			goal.tile = enemy->visitablePos();
			goal.value = threatWorth(cb, id);
			demand(cb, goal, *enemy, attackerWith(strongest), strongest ? fieldPower(*strongest) : 0, false, *this);
			wanted.push_back(goal);
		}
	std::ranges::sort(wanted, [](const Goal & left, const Goal & right)
	{
		return left.value != right.value ? left.value > right.value : left.target < right.target;
	});
}

void Strategy::planGathering(CCallback & cb)
{
	gather.reset();
	if(std::ranges::none_of(wanted, [](const Goal & each) { return each.status == Goal::Status::SHORT_OF_POWER && each.kind != Goal::Kind::HOLD_TOWN; }))
		return;
	// The strongest army now, and the hero who may command the largest one: whichever ends up stronger
	// once everything at hand has joined it.
	const CGHeroInstance * carrier = nullptr;
	double leadership = 1, together = 0;
	const auto * strongest = cb.getHero(strong);
	const auto * commander = cb.getHero(leading);
	for(const auto * candidate : {strongest, commander})
	{
		if(!candidate || (candidate == carrier))
			continue;
		double reachable = fieldStrength(*candidate);
		const double factor = std::max(1.0, candidate->getHeroStrength());
		for(const auto * hero : cb.getHeroesInfo())
			if(hero != candidate && !hero->isGarrisoned() && !keepsHome(cb, *hero))
				if(const auto delivery = planDelivery(*hero, *candidate, cb.getCalendar().getCurrentDay(), std::nullopt, Handover::POOLING))
					reachable += delivery->value;
		for(const auto * town : cb.getTownsInfo())
			reachable += refitGain(cb, *town, *candidate);
		if(reachable * factor > together)
		{
			together = reachable * factor;
			leadership = factor;
			carrier = candidate;
		}
	}
	if(!carrier)
		return;
	// The most valuable goal that all this can reach; a stronger one keeps waiting for growth.
	for(const auto & candidate : wanted)
		if(candidate.status == Goal::Status::SHORT_OF_POWER && candidate.kind != Goal::Kind::HOLD_TOWN && candidate.value > 0 && together >= candidate.required)
		{
			gather = Gathering{candidate, (candidate.required - fieldPower(*carrier)) / leadership};
			gather->goal.carrier = carrier->id;
			gather->goal.held = fieldPower(*carrier);
			return;
		}
}

void Strategy::remember(CCallback & cb)
{
	const int day = cb.getCalendar().getCurrentDay();
	const auto name = cb.getPlayerID()->toString();
	for(const auto & goal : wanted)
	{
		if(goal.status == Goal::Status::ACCEPTED)
		{
			if(goal.overdue)
			{
				if(reported != day)
					logAi->debug("HorizonsAI goal player %s day %d %s, overdue", name, day, describe(goal));
				continue; // the refusal is kept, or the goal would be refused again at the next look
			}
			if(const auto past = refused.extract(goal.target))
				logAi->debug("HorizonsAI goal player %s day %d %s after %d days, then needing %.0f and holding %.0f", name, day,
					describe(goal), day - past.mapped().since, past.mapped().required, past.mapped().held);
			else if(reported != day)
				logAi->debug("HorizonsAI goal player %s day %d %s", name, day, describe(goal));
			continue;
		}
		const auto [memory, fresh] = refused.try_emplace(goal.target, Refusal{day, goal.required, goal.held});
		if(fresh || reported != day)
			logAi->debug("HorizonsAI goal player %s day %d %s, refused since day %d", name, day, describe(goal), memory->second.since);
	}
	std::erase_if(refused, [this](const auto & entry) { return !goalFor(entry.first); });
	if(gather && reported != day)
		logAi->debug("HorizonsAI gathering player %s day %d for %s", name, day, describe(gather->goal));
	reported = day;
}
}
