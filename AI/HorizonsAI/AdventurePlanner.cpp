/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AdventurePlanner.h"
#include "ArmyRefit.h"
#include "Artifacts.h"
#include "Exploration.h"
#include "GuardForecast.h"
#include "Reinforcements.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "Strategy.h"
#include "TownVisits.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/gameState/SightWatch.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/NeutralEncounter.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/Problem.h"
#include "../../lib/spells/adventure/TownPortalEffect.h"
#include "../../lib/spells/adventure/DimensionDoorEffect.h"
#include <cmath>
#include <functional>

namespace horizons
{
namespace
{
struct Candidate
{
	Destination goal;
	CGPath path;
	double reward, danger, loss, score;
};

/// Score of an accepted goal whose projected loss exceeds its worth: better than resting, and the
/// cheaper of two such goals first, but behind everything else a hero can do.
double lastResortScore(double loss)
{
	return 1 / (1 + loss);
}

std::optional<Advance> recallDefender(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign,
	const CPathsInfo & paths,const std::map<ObjectInstanceID,Invasion> & invasions)
{
	if(invasions.empty()) return {};
	const auto * spell = SpellID(SpellID::TOWN_PORTAL).toSpell();
	if(!spell || !spell->isAdventure() || !hero.canCastThisSpell(spell)) return {};
	const auto & mechanics = spell->getAdventureMechanics();
	const auto * effect = mechanics.getEffectAs<TownPortalEffect>(&hero);
	if(!effect || hero.movementPointsRemaining() < effect->getMovementPointsRequired(&hero)) return {};
	const CGTownInstance * nearest = nullptr;
	if(!effect->townSelectionAllowed(&hero))
	{
		auto pool = effect->usesNearestControlledTown(&hero) ? effect->getControlledTowns(cb,&hero) : cb.getTownsInfo(false);
		std::erase_if(pool,[&](const auto * t){ return cb.getPlayerRelations(t->getOwner(),hero.getOwner()) == PlayerRelations::ENEMIES; });
		nearest = effect->findNearestTown(hero.visitablePos(),pool);
	}
	std::optional<Advance> best;
	for(const auto * town : cb.getTownsInfo())
	{
		const auto invasion = invasions.find(town->id);
		if(invasion == invasions.end() || town->getVisitingHero() || (!effect->townSelectionAllowed(&hero) && nearest != town)) continue;
		const Destination goal{town->id,town->visitablePos()};
		const auto * walk = paths.getPathInfo(goal.tile);
		if((walk->reachable() && !walk->turns) || campaign.exhausted.contains(goal)
			|| campaign.crossed.contains({hero.visitablePos(),goal.tile})) continue;
		spells::detail::ProblemImpl problem;
		if(!mechanics.canBeCastAt(problem,&cb,&hero,goal.tile)) continue;
		const auto utility = static_cast<float>(invasion->second.priority);
		if(best && best->utility >= utility) continue;
		best = Advance{goal,{goal.tile},EPathfindingLayer::LAND,utility,0};
		best->spell = spell->id;
	}
	return best;
}

/// What reinforcing the hero in its own town adds to the goal the player gathers for.
double gatheringWorth(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero, const Strategy & strategy)
{
	const auto & gathering = strategy.gathering();
	if(!gathering || gathering->goal.carrier != hero.id || gathering->shortfall <= 0)
		return 0;
	return gathering->goal.value * std::min(1.0, strategy.refitGain(cb, town, hero) / gathering->shortfall);
}

/// What the courier's artifacts are worth to the leading or the strongest hero.
double giftWorth(const CGHeroInstance & courier, const CGHeroInstance & receiver, const Strategy & strategy)
{
	return strategy.commands(receiver) && !strategy.commands(courier) ? adventureSettings().heroes.artifactShare * planArtifacts(receiver, &courier).gain : 0;
}

double objectiveReward(const CGObjectInstance & obj, const CGHeroInstance & hero, CCallback & cb,
	const std::map<ObjectInstanceID,Invasion> & invasions, const std::map<MapObjectSubID,int> & ownedMines,
	const HeroCampaign & campaign, const Strategy & strategy)
{
	const bool ours = obj.getOwner() == hero.getOwner();
	const bool allied = obj.getOwner().isValidPlayer()
		&& cb.getPlayerRelations(obj.getOwner(), hero.getOwner()) != PlayerRelations::ENEMIES;
	double row = adventureSettings().rewardFor(obj, hero.getOwner(), &hero) * strategy.weigh(obj.ID);
	if(const auto * price = row > 0 ? adventureSettings().priceOf(obj.ID) : nullptr)
		row = strategy.affords(cb, *price) ? std::max(0.0, row - adventureSettings().heroes.goldWorth * (*price)[GameResID::GOLD]) : 0;
	switch(obj.ID.toEnum())
	{
	case Obj::TOWN:
		if(!allied) return strategy.conquestWorth(cb, obj);
		if(ours && !static_cast<const CGTownInstance &>(obj).getVisitingHero())
		{
			if(const auto invasion = invasions.find(obj.id); invasion != invasions.end())
				return invasion->second.priority;
			const auto & town = static_cast<const CGTownInstance &>(obj);
			return reinforcementValue(cb, town, hero, strategy) + gatheringWorth(cb, town, hero, strategy) + strategy.boatWorth(cb, hero, town.id) + visitWorth(town, hero, strategy)
				+ strategy.stationWorth(cb, hero, town);
		}
		return 0;
	case Obj::HERO:
		if(ours && obj.id != hero.id)
		{
			const auto & receiver = static_cast<const CGHeroInstance &>(obj);
			if(governorAtHome(receiver) && !invasions.contains(receiver.getVisitedTown()->id)) return 0;
			const double gifts = giftWorth(hero, receiver, strategy);
			if(const auto delivery = planDelivery(hero,receiver,cb.getCalendar().getCurrentDay()))
				return std::min(7000.0,delivery->value) + gifts;
			return gifts;
		}
		// A hostile visitor shares the town encounter. Offering a second, cheaper
		// fight here bypasses the town's garrison and fortification estimate.
		if(!allied)
		{
			for(const auto * occupant : cb.getVisitableObjs(obj.visitablePos(), false))
				if(occupant->ID == Obj::TOWN && occupant->visitablePos() == obj.visitablePos())
					return 0;
		}
		return allied ? 0 : row + strategy.threatWorth(cb, obj.id);
	case Obj::MINE:
	{
		if(allied) return 0;
		// The first source solves a shortage. Additional mines of the same
		// resource have diminishing value, especially when rival scouts keep
		// trading ownership and our treasury already holds weeks of output.
		const auto owned = ownedMines.find(obj.subID);
		if(owned == ownedMines.end()) return row;
		const auto & mine = static_cast<const CGMine &>(obj);
		const bool surplus = !mine.isAbandoned() && cb.getResourceAmount(mine.producedResource)
			>= 14 * static_cast<int>(std::max(1u,mine.producedQuantity));
		return row / (1 + owned->second * (surplus ? 2.0 : 0.5));
	}
	case Obj::GARRISON: case Obj::GARRISON2:
	{
		// An empty or friendly garrison is passable and needs no visit.
		const auto * troops = dynamic_cast<const CArmedInstance *>(&obj);
		return allied || !troops || !troops->stacksCount() ? 0 : row;
	}
	case Obj::BORDERGUARD:
	{
		// With the key in hand one visit removes it; without, the visit is wasted.
		const auto * goal = strategy.goalFor(obj.id);
		return goal && goal->status == Goal::Status::ACCEPTED ? goal->value : 0;
	}
	case Obj::CREATURE_GENERATOR1: case Obj::CREATURE_GENERATOR2:
	case Obj::CREATURE_GENERATOR3: case Obj::CREATURE_GENERATOR4:
		if(ours)
			if(const auto * dwelling = dynamic_cast<const CGDwelling *>(&obj))
				return reinforcementValue(cb, *dwelling, hero, strategy);
		return allied ? 0 : row;
	case Obj::REDWOOD_OBSERVATORY: return hiddenAround(cb, obj.visitablePos()) * adventureSettings().exploration.tile;
	case Obj::SUBTERRANEAN_GATE:
		return unexploredGate(obj, cb, hero, campaign) ? row : 0;
	case Obj::BOAT: return strategy.boardingWorth(hero, obj.id);
	case Obj::SHIPYARD: return std::max(row, strategy.boatWorth(cb, hero, obj.id));
	// A tent records the visiting player, not the hero: one visit opens its gates for all of them.
	case Obj::KEYMASTER: return row > 0 ? std::max(row, strategy.keyWorth(obj)) : 0;
	default: return row;
	}
}

/// Where a route from the sea first touches land; an invalid tile when it stays afloat.
int3 firstLanding(const CGPath & path)
{
	const auto shore = std::find_if(path.nodes.rbegin(), path.nodes.rend(), [](const CGPathNode & node) { return node.layer == EPathfindingLayer::LAND; });
	return shore == path.nodes.rend() ? int3(-1) : shore->coord;
}

/// `free`: going ashore on the way costs nothing.
std::optional<Candidate> objectCandidate(const CGObjectInstance & obj, double reward, bool free, double strength, double multiplier,
	const Attacker & attacker, CCallback & cb, const CPathsInfo & paths, const HeroCampaign & campaign, const Strategy & strategy)
{
	const auto & hero = attacker.hero;
	const auto pos = obj.visitablePos();
	const Destination destination{obj.id, pos};
	if(reward <= 0 || !cb.isVisible(pos) || campaign.exhausted.contains(destination) || hero.visitablePos() == pos)
		return {};
	// A hero standing on a dwelling, mine or gate intercepts the visit.
	// A town is different because its visitor and garrison defend together.
	if(obj.ID != Obj::HERO && obj.ID != Obj::TOWN)
		for(const auto * occupant : cb.getVisitableObjs(pos, false))
			if(occupant->ID == Obj::HERO && occupant->id != hero.id)
				return {};
	const bool friendly = obj.getOwner().isValidPlayer()
		&& cb.getPlayerRelations(obj.getOwner(), hero.getOwner()) != PlayerRelations::ENEMIES;
	const auto opposition = friendly ? Opposition{} : assessOpposition(obj, attacker, cb);
	double factor = opposition.lossFactor;
	double danger = opposition.expected;
	double risk = opposition.risk;
	double experience = opposition.experience;
	CGPath path;
	const auto guarding = cb.getGuardingCreatures(pos, &hero);
	const bool accessible = paths.getPath(path, pos);
	for(const auto * guard : guarding)
	{
		if(!cb.isVisible(guard)) return {};
		if(guard == &obj) continue;
		const auto stationed = assessOpposition(*guard, attacker, cb);
		const double guardPower = stationed.expected;
		experience += stationed.experience;
		if(guardPower > 0) factor = (danger * factor + guardPower * stationed.lossFactor) / (danger + guardPower);
		danger += guardPower;
		risk += stationed.risk;
		if(!accessible && path.nodes.empty())
			paths.getPath(path, guard->visitablePos());
	}
	if(!routeAllowed(path, campaign)) return {};
	if(friendly && obj.ID == Obj::HERO)
	{
		if(path.lastNode().turns != 0) return {};
		const auto delivery = planDelivery(hero,static_cast<const CGHeroInstance &>(obj),cb.getCalendar().getCurrentDay(),path.lastNode().moveRemains);
		const double gifts = giftWorth(hero, static_cast<const CGHeroInstance &>(obj), strategy);
		if(!delivery && gifts <= 0) return {};
		reward = std::min(reward, (delivery ? delivery->value : 0) + gifts);
	}
	// Beating an enemy army or taking a held town is worth more the more it removes.
	if(!friendly && (obj.ID == Obj::HERO || obj.ID == Obj::TOWN))
		reward = conquestReward(reward,danger);
	const double heroPower = strength * multiplier;
	const double ratio = danger / heroPower;
	// A blocker counts for what it opens once the hero has the power its goal requires, whoever
	// else stands guard over it. Below that it keeps its own small reward, so a large prize never
	// makes a close fight look acceptable.
	const auto * goal = strategy.goalFor(obj.id);
	const bool pursued = goal && goal->kind == Goal::Kind::OPEN_BLOCKER && Strategy::within(*goal, heroPower)
		&& heroPower >= adventureSettings().goals.expectedMargin * danger;
	if(pursued)
		reward = std::max(reward, goal->value);
	// Experience makes a safe fight more attractive, never a close one acceptable.
	const auto & fights = adventureSettings().fights;
	const auto & level = playLevel(cb);
	if(heroPower >= fights.experienceMargin * danger)
		reward += strategy.experienceWorth(hero) * experience;
	const double travel = path.lastNode().getCost();
	const bool decisive = strategy.match() && strategy.match()->holdsRivalHero(cb, obj);
	if(decisive && travel <= adventureSettings().tournament.huntDays)
		reward += adventureSettings().tournament.rivalHero;
	const double loss = std::min(strength, strength * std::pow(ratio, fights.lossExponent) * factor * level.lossShare);
	// Written only when tracing: there are hundreds a turn, and each line costs a flush.
	if(danger > 0)
		logAi->trace("HorizonsAI guard choice hero %d objective %d kind %d at %s reward %.0f days %.2f danger %.0f projected loss %.0f safety ratio %.2f",
			hero.id.getNum(),obj.id.getNum(),obj.ID.getNum(),pos.toString(),reward,path.lastNode().getCost(),danger,loss,ratio);
	const double limit = strategy.acceptRatio(cb, strength, obj);
	// Where the hero is the match, a hidden number counts at the upper end of its band.
	if(ratio >= limit || (strategy.match() && risk >= limit * heroPower)) return {};
	// Whoever gets there first helps the enemy, and a long march ends somewhere else than it was planned for.
	if(!friendly && obj.getOwner().isValidPlayer() && (obj.ID == Obj::HERO || obj.ID == Obj::TOWN)
		&& (travel > level.attackDays
			|| danger + strategy.threats().relief(pos, travel, obj.ID == Obj::HERO ? obj.id : ObjectInstanceID::NONE) >= limit * heroPower))
		return {};
	const double ashore = free ? 0 : strategy.landingCost(hero, firstLanding(path));
	const double price = loss + fights.ruinChance(ratio) * (strength - loss);
	double score = (reward - ashore - 0.8 * price) / (0.6 + travel);
	if(score <= 0 && pursued && !ashore) score = lastResortScore(loss);
	if(score <= 0) return {};
	return Candidate{destination, std::move(path), reward, danger, loss, score};
}

// Estimate a legal walking corridor by reversing a known approach to the
// last shared tile. Only ordinary land routes admit this approximation.
double connectingDays(const CGPath & first, const CGPath & second)
{
	for(const auto * path : {&first, &second})
		for(const auto & node : path->nodes)
			if(node.layer != EPathfindingLayer::LAND || node.isTeleportAction()) return 100;
	auto a = first.nodes.rbegin();
	auto b = second.nodes.rbegin();
	double common = 0;
	while(a != first.nodes.rend() && b != second.nodes.rend() && a->coord == b->coord)
	{
		common = a->cost + b->cost;
		++a; ++b;
	}
	return std::max(0.1, first.lastNode().cost + second.lastNode().cost - common);
}

void scoreContinuations(std::vector<Candidate> & options, double strength, double multiplier, double acceptRatio, int followUps)
{
	std::stable_sort(options.begin(), options.end(), [](const Candidate & a, const Candidate & b){ return a.score > b.score; });
	const auto count = std::min<size_t>(followUps, options.size());
	for(size_t i = 0; i < count; ++i)
	{
		auto & first = options[i];
		double best = 0;
		for(size_t j = 0; j < count; ++j)
		{
			if(i == j) continue;
			const auto & later = options[j];
			const auto days = first.path.lastNode().cost + connectingDays(first.path, later.path);
			const auto remaining = strength - first.loss;
			if(days > 3 || later.danger >= acceptRatio * remaining * multiplier) continue;
			best = std::max(best, (later.reward - later.loss) * remaining / strength / (1 + days));
		}
		first.score += 0.5 * best;
	}
}

std::optional<int3> shortcut(CCallback & cb, const CGHeroInstance & hero, const Candidate & objective,
	const HeroCampaign & campaign)
{
	if(objective.path.lastNode().cost < 0.7 || objective.goal.object == ObjectInstanceID::NONE) return {};
	const auto * spell = SpellID(SpellID::DIMENSION_DOOR).toSpell();
	if(!spell || !spell->isAdventure() || !hero.canCastThisSpell(spell)) return {};
	const auto & mechanics = spell->getAdventureMechanics();
	const auto * effect = mechanics.getEffectAs<DimensionDoorEffect>(&hero);
	spells::detail::ProblemImpl problem;
	if(!effect || !mechanics.canBeCast(problem,&cb,&hero)) return {};
	const auto expense = effect->getMovementPointsTaken(&hero,hero.movementPointsRemaining());
	const double minimum = 0.3 + static_cast<double>(expense) / std::max(1,hero.movementPointsLimit());
	for(const auto & node : objective.path.nodes)
	{
		if(node.cost < minimum) break;
		if(node.layer != EPathfindingLayer::LAND || node.action != EPathNodeAction::NORMAL
			|| !cb.isVisible(node.coord) || !cb.getGuardingCreatures(node.coord,&hero).empty()
			|| !cb.getVisitableObjs(node.coord,false).empty()
			|| campaign.crossed.contains({hero.visitablePos(),node.coord})) continue;
		if(mechanics.canBeCastAt(problem,&cb,&hero,node.coord)) return node.coord;
	}
	return {};
}
}

double enemyHeroFactor(int level)
{
	// An enemy's skills, spells and mana stay hidden; its level stands in for them.
	const auto & fights = adventureSettings().fights;
	return std::min(fights.heroFactor + fights.heroLevelFactor * std::max(0, level - 1), fights.heroFactorLimit);
}

double conquestReward(double base, double defeatedStrength)
{
	return base + 0.6 * std::max(0.0,defeatedStrength);
}

namespace
{
/// The army met on the next tile of a route when its number could be known and is not. A person is asked about it there.
std::optional<ObjectInstanceID> uncountedArmy(const CCallback & cb, const CGHeroInstance & hero, const CGPathNode & next)
{
	const auto * army = neutralEncounter::armyMetAt(cb, hero, next);
	return army && cb.isSeenNow(army) && !isCounted(cb, hero, *army) ? std::optional(army->id) : std::nullopt;
}
}

/// The first leg of the route to the chosen objective, cut where the hero must replan.
std::optional<Advance> advanceToward(CCallback & cb, const CGHeroInstance & hero, const Candidate & best,
	const HeroCampaign & campaign)
{
	Advance result{best.goal,{},best.path.nextNode().layer,static_cast<float>(best.score),static_cast<uint64_t>(best.loss)};
	if(const auto landing = shortcut(cb,hero,best,campaign))
	{
		result.steps.push_back(*landing);
		result.spell = SpellID::DIMENSION_DOOR;
		return result;
	}
	if(best.path.nextNode().isTeleportAction())
	{
		result.activateTeleport = true;
		result.teleportExit = best.path.nextNode().coord;
		result.steps.push_back(*result.teleportExit);
		return result;
	}
	const bool secondLook = needsSecondLook(cb, best.goal, adventureSettings().safety.secondLook);
	const int sight = secondLook ? SightWatch::watchRadius(hero) : 0;
	auto previous = hero.visitablePos();
	for(auto it = std::next(best.path.nodes.rbegin()); it != best.path.nodes.rend(); ++it)
	{
		if(it->turns || it->layer != result.layer || it->isTeleportAction() || campaign.crossed.contains({previous,it->coord})) break;
		if(const auto army = uncountedArmy(cb, hero, *it))
		{
			if(result.steps.empty())
				result.uncounted = army;
			break;
		}
		result.steps.push_back(it->coord);
		previous = it->coord;
		if(secondLook && it->coord.z == best.goal.tile.z && static_cast<int>(it->coord.dist(best.goal.tile, int3::DIST_2D)) <= sight) break;
		if(it->action != EPathNodeAction::NORMAL || !cb.getVisitableObjs(it->coord,false).empty())
		{
			const auto next = std::next(it);
			if(next != best.path.nodes.rend() && next->isTeleportAction()) result.teleportExit = next->coord;
			break;
		}
	}
	return result.steps.empty() && !result.uncounted ? std::nullopt : std::optional<Advance>(std::move(result));
}

namespace
{
constexpr int noRefuge = std::numeric_limits<int>::max() / 2;

/// Movement the hero needs from where it stands to the nearest tile outside the enemies' reach.
int distanceToRefuge(const CGHeroInstance & hero, const CPathsInfo & paths, const int3 & size, const std::function<bool(const int3 &)> & endangered)
{
	int refuge = noRefuge;
	int3 tile(0, 0, hero.visitablePos().z);
	for(tile.y = 0; tile.y < size.y; ++tile.y)
		for(tile.x = 0; tile.x < size.x; ++tile.x)
			if(const auto * node = paths.getPathInfo(tile); node->reachable() && !node->turns && node->accessible == EPathAccessibility::ACCESSIBLE
				&& hero.movementPointsRemaining() - node->moveRemains < refuge && !endangered(tile))
				refuge = hero.movementPointsRemaining() - node->moveRemains;
	return refuge;
}

/// Whether the hero is in an enemy's reach when today's part of the route is done, with too little
/// movement left to go back along it to a safe place.
bool endsInDanger(const CGPath & path, int refuge, const std::function<bool(const int3 &)> & endangered)
{
	const auto stop = std::ranges::find(path.nodes, 0, &CGPathNode::turns); // Nodes run from the goal to the hero.
	if(stop == path.nodes.end() || !endangered(stop->coord))
		return false;
	const int left = stop == path.nodes.begin() ? stop->moveRemains : 0;
	return path.nodes.back().moveRemains - stop->moveRemains + refuge > left
		&& std::none_of(stop, path.nodes.end(), [&](const CGPathNode & node)
			{ return node.moveRemains - stop->moveRemains <= left && !endangered(node.coord); });
}

}

bool needsSecondLook(const CCallback & cb, const Destination & goal, SecondLook setting)
{
	if(setting == SecondLook::NONE || !cb.isVisible(goal.tile) || cb.isSeenNow(goal.tile))
		return false;
	if(setting == SecondLook::ALL)
		return true;
	const auto * object = cb.getObj(goal.object, false);
	return object && (object->ID == Obj::TOWN || object->ID == Obj::GARRISON || object->ID == Obj::GARRISON2)
		&& cb.getPlayerRelations(object->getOwner(), *cb.getPlayerID()) == PlayerRelations::ENEMIES;
}

std::optional<Advance> planRendezvous(CCallback & cb, const CGHeroInstance & hero, const CGHeroInstance & other,
	const HeroCampaign & campaign, const Strategy & strategy, double worth)
{
	const Destination goal{other.id, other.visitablePos()};
	const auto & paths = strategy.routesToward(cb, hero, goal.tile);
	CGPath path;
	if(!paths.getPath(path, goal.tile) || !routeAllowed(path, campaign))
		return std::nullopt;
	for(const auto & node : path.nodes)
		if(node.action == EPathNodeAction::BATTLE || node.action == EPathNodeAction::TELEPORT_BATTLE)
			return std::nullopt;
	if(endsInDanger(path, noRefuge, [&](const int3 & tile) { return strategy.threats().endangers(cb, tile, fieldPower(hero), strategy.caution(hero)); }))
		return std::nullopt;
	const double score = worth / (0.6 + path.lastNode().getCost());
	return advanceToward(cb, hero, Candidate{goal, std::move(path), worth, 0, 0, score}, campaign);
}

std::optional<Advance> planAdventure(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign)
{
	Strategy strategy;
	strategy.reconsider(cb);
	return planAdventure(cb, hero, campaign, strategy);
}

namespace
{
bool holdsWith(CCallback & cb, ObjectInstanceID town, const CGHeroInstance & hero, const Invasion & invasion)
{
	const auto * place = dynamic_cast<const CGTownInstance *>(cb.getObj(town, false));
	return place && Threats::heldPower(*place, fieldPower(hero)) >= invasion.strength;
}
}

bool holdsThreatenedTown(CCallback & cb, const CGHeroInstance & hero, const Strategy & strategy)
{
	const auto * station = hero.getVisitedTown();
	const auto & invasions = strategy.threats().invasions();
	const auto invasion = station ? invasions.find(station->id) : invasions.end();
	return invasion != invasions.end() && (cb.getTownsInfo().size() == 1 || holdsWith(cb, station->id, hero, invasion->second));
}

namespace
{
/// A place that keeps the hero further from the enemy must do so by this part of a day to be worth the walk.
constexpr double worthwhileRespite = 0.05;

/// The way out for a hero an enemy army would beat where it stands: of the places it gets to today the one
/// the enemy takes longest to reach, up to `wanted` days, and the nearest of those. An own town that holds
/// with the hero is as good as any. When all are within `least` days, a nearby army strong enough with its troops.
/// `known` is how long the hero has without this, where it stands or where its errand ends.
std::optional<Advance> takeShelter(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign, const CPathsInfo & paths,
	const Threats & threats, const Menace & menace, double power, double known, double least, double wanted)
{
	const auto here = hero.visitablePos();
	const auto size = cb.getMapSize();
	std::optional<Candidate> best;
	double safest = known + worthwhileRespite;
	const auto consider = [&](const Destination & goal, double respite)
	{
		const auto * node = paths.getPathInfo(goal.tile);
		CGPath path;
		if(!node->reachable() || node->turns || respite < safest || (best && respite < safest + worthwhileRespite && node->cost >= best->path.lastNode().cost)
			|| !paths.getPath(path, goal.tile) || !routeAllowed(path, campaign) || std::ranges::any_of(path.nodes, [](const CGPathNode & step)
				{ return step.action == EPathNodeAction::BATTLE || step.action == EPathNodeAction::TELEPORT_BATTLE; }))
			return;
		safest = std::max(safest, respite);
		best = Candidate{goal, std::move(path), 0, 0, 0, 0};
	};
	for(const auto * town : cb.getTownsInfo())
		if(!town->getVisitingHero() && !threats.endangers(cb, town->visitablePos(), power, wanted))
			consider({town->id, town->visitablePos()}, wanted);
	int3 tile(0, 0, here.z);
	for(tile.y = 0; tile.y < size.y; ++tile.y)
		for(tile.x = 0; tile.x < size.x; ++tile.x)
			if(const auto * node = paths.getPathInfo(tile); node->reachable() && !node->turns && tile != here && node->accessible == EPathAccessibility::ACCESSIBLE)
				consider({ObjectInstanceID::NONE, tile}, std::min(wanted, threats.respite(tile, power)));
	bool handover = false;
	if(!best || safest <= least)
		for(const auto * friendHero : cb.getHeroesInfo())
			if(const auto delivery = friendHero->id == hero.id || friendHero->isGarrisoned() ? std::nullopt
				: planDelivery(hero, *friendHero, cb.getCalendar().getCurrentDay(), std::nullopt, Handover::POOLING))
				if((fieldStrength(*friendHero) + delivery->value) * std::max(1.0, friendHero->getHeroStrength()) >= menace.strength)
				{
					consider({friendHero->id, friendHero->visitablePos()}, wanted);
					handover = best && best->goal.object == friendHero->id;
				}
	if(!best)
		return std::nullopt;
	auto result = advanceToward(cb, hero, *best, campaign);
	if(result)
		result->handover = handover;
	logAi->debug("HorizonsAI hero %d takes shelter at %s from hero %d of power %.0f, %.1f days away%s", hero.id.getNum(), best->goal.tile.toString(),
		menace.hero.getNum(), menace.strength, safest, handover ? " with another army" : "");
	return result;
}
}

namespace
{
/// The way to the nearest own town for a hero that found nothing to do: there it is safe, can govern and can be hired again.
std::optional<Advance> goHome(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign, const CPathsInfo & paths, const Strategy & strategy)
{
	const auto * station = hero.getVisitedTown();
	if(strategy.commands(hero) || (station && station->getOwner() == hero.getOwner()))
		return std::nullopt;
	std::optional<Candidate> best;
	double nearest = adventureSettings().safety.homeDays;
	for(const auto * town : cb.getTownsInfo())
	{
		const Destination goal{town->id, town->visitablePos()};
		const auto * node = paths.getPathInfo(goal.tile);
		CGPath path;
		if(town->getVisitingHero() || !node->reachable() || node->cost > nearest || campaign.exhausted.contains(goal)
			|| strategy.threats().endangers(cb, goal.tile, fieldPower(hero), strategy.caution(hero)) || !paths.getPath(path, goal.tile)
			|| !routeAllowed(path, campaign) || std::ranges::any_of(path.nodes, [](const CGPathNode & step)
				{ return step.action == EPathNodeAction::BATTLE || step.action == EPathNodeAction::TELEPORT_BATTLE; }))
			continue;
		nearest = node->cost;
		best = Candidate{goal, std::move(path), 0, 0, 0, 0};
	}
	return best ? advanceToward(cb, hero, *best, campaign) : std::nullopt;
}
}

namespace
{
/// The way to the town where the hero gathers troops before a scheduled fight.
std::optional<Advance> goToMuster(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign, const CPathsInfo & paths,
	const CGTownInstance & town, int refuge, const std::function<bool(const int3 &)> & endangered)
{
	const Destination goal{town.id, town.visitablePos()};
	CGPath path;
	if(campaign.exhausted.contains(goal) || !paths.getPath(path, goal.tile) || !routeAllowed(path, campaign)
		|| endsInDanger(path, refuge, endangered) || std::ranges::any_of(path.nodes, [](const CGPathNode & step)
			{ return step.action == EPathNodeAction::BATTLE || step.action == EPathNodeAction::TELEPORT_BATTLE; }))
		return std::nullopt;
	logAi->debug("HorizonsAI hero %d gathers for the fight at town %d, %.1f days away", hero.id.getNum(), town.id.getNum(), path.lastNode().cost);
	return advanceToward(cb, hero, Candidate{goal, std::move(path), 0, 0, 0, 0}, campaign);
}

/// Whether the hero that holds a town may leave it for this: to beat the only attacker, to take a town today that
/// makes up for this one, or for an errand from which it is back by the evening with enough left to hold the town.
bool maySally(const Candidate & option, const CGObjectInstance & object, const CGHeroInstance & hero, const CGTownInstance & station,
	const Invasion & invasion, bool last)
{
	if(option.path.lastNode().turns)
		return false;
	if(invasion.attackers.contains(object.id))
		return invasion.attackers.size() == 1;
	if(object.ID == Obj::TOWN && object.getOwner() != hero.getOwner())
		return last || option.reward >= invasion.priority;
	// The way back may cost a little more: it leads over other ground.
	const int left = option.path.lastNode().moveRemains;
	if(1.2 * (hero.movementPointsRemaining() - left) > left)
		return false;
	const double before = fieldStrength(hero);
	const double after = before > 0 ? fieldPower(hero) * std::max(0.0, before - option.loss) / before : 0;
	return option.loss <= 0 || Threats::heldPower(station, after) >= invasion.strength;
}
}

std::optional<Advance> planAdventure(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign, const Strategy & strategy)
{
	const auto & paths = strategy.routes(cb, hero);
	const auto visible = cb.getAllVisitableObjs();
	const auto strength = fieldStrength(hero);
	const double multiplier = std::max(1.0, hero.getHeroStrength());
	const auto & threats = strategy.threats();
	const auto * station = hero.getVisitedTown();
	// A threatened town calls the hero that can hold it, not every hero in turn.
	auto invasions = threats.invasions();
	std::erase_if(invasions, [&](const auto & each) { return each.second.defender != hero.id && (!station || each.first != station->id); });
	// Where the hero is the match it does not go to a town that falls with it, unless that is the last one.
	if(strategy.match() && cb.getTownsInfo().size() > 1)
		std::erase_if(invasions, [&](const auto & each)
			{ return (!station || each.first != station->id) && !holdsWith(cb, each.first, hero, each.second); });
	const bool defending = holdsThreatenedTown(cb, hero, strategy);
	if(!defending)
		if(auto recall = recallDefender(cb,hero,campaign,paths,invasions)) return recall;
	std::map<MapObjectSubID,int> ownedMines;
	for(const auto * obj : visible)
		if(obj->ID == Obj::MINE && obj->getOwner() == hero.getOwner()) ++ownedMines[obj->subID];
	const double wide = strategy.caution(hero);
	const double narrow = strategy.match() ? wide : std::min(wide, adventureSettings().safety.reachMargin); // No bold errands where the hero is the match.
	const auto endangered = [&](double loss, double days) -> std::function<bool(const int3 &)>
	{
		return [&cb, &threats, power = (strength - loss) * multiplier, days](const int3 & tile)
			{ return threats.endangers(cb, tile, power, days) != nullptr; };
	};
	const auto * menace = threats.endangers(cb, hero.visitablePos(), strength * multiplier, wide);
	const int refuge = menace ? distanceToRefuge(hero, paths, cb.getMapSize(), endangered(0, wide)) : noRefuge;
	const int nearRefuge = menace && narrow < wide ? distanceToRefuge(hero, paths, cb.getMapSize(), endangered(0, narrow)) : refuge;
	const Attacker attacker(hero);
	std::vector<Candidate> options;
	// Second choices: `bold` ends the day where an enemy arrives the day after, `risky` where it arrives next turn.
	std::optional<Candidate> bold, risky;
	const auto collect = [&](bool aboard)
	{
		for(const auto * object : visible)
		{
			// Rewards look into towns and armies: ask only for what the hero can get to.
			const auto pos = object->visitablePos();
			if(!cb.isVisible(pos) || (!paths.getPathInfo(pos)->reachable() && cb.getGuardingCreatures(pos, &hero).empty())) continue;
			const double reward = objectiveReward(*object, hero, cb, invasions, ownedMines, campaign, strategy);
			if(auto option = objectCandidate(*object, reward, !aboard || invasions.contains(object->id), strength, multiplier, attacker, cb, paths, campaign, strategy))
			{
				if(defending && !maySally(*option, *object, hero, *station, invasions.at(station->id), cb.getTownsInfo().size() == 1)) continue;
				// Whoever is called to hold a town goes there because of the enemy.
				if(invasions.contains(object->id) || !endsInDanger(option->path, refuge, endangered(option->loss, wide)))
					options.push_back(std::move(*option));
				else if(auto & second = narrow < wide && !endsInDanger(option->path, nearRefuge, endangered(option->loss, narrow)) ? bold : risky;
					!second || option->score > second->score)
					second = std::move(option);
			}
		}
		scoreContinuations(options,strength,multiplier,strategy.acceptRatio(cb,strength),playLevel(cb).followUps);
		if(!defending)
		{
			if(auto scout = exploreFrontiers(cb, hero, paths, campaign,
				[&, exposed = endangered(0, wide)](const CGPath & path)
					{ return (aboard && strategy.landingCost(hero, firstLanding(path)) > 0) || endsInDanger(path, refuge, exposed); }, strategy))
				options.push_back({scout->goal, std::move(scout->path), 0, 0, 0, strategy.match() ? scout->score * strategy.match()->payoff(adventureSettings().goals.horizonDays) : scout->score});
		}
	};
	collect(hero.inBoat());
	// The voyage has nothing left the hero could do: it may as well go home.
	if(options.empty() && hero.inBoat())
		collect(false);
	const Candidate * best = nullptr;
	for(auto & option : options)
	{
		if(option.goal == campaign.objective)
			option.score *= 1.15;
		if(!best || option.score > best->score || (option.score == best->score && option.goal < best->goal))
			best = &option;
	}
	// Before a scheduled fight the troops in the towns come first. Only the rival's hero within reach is worth more.
	const auto * prey = strategy.match() && best ? cb.getObj(best->goal.object, false) : nullptr;
	if(const auto stop = strategy.match() && !defending && !(prey && strategy.match()->holdsRivalHero(cb, *prey))
		? strategy.match()->muster(cb, hero, strategy, best ? std::optional(best->goal.tile) : std::nullopt) : std::nullopt)
	{
		if(stop->stay && !menace)
			return std::nullopt;
		if(auto trip = stop->stay ? std::nullopt : goToMuster(cb, hero, campaign, paths, *stop->town, refuge, endangered(0, wide)))
			return trip;
	}
	if(!defending && (!best || best->score < adventureSettings().value(Obj::SUBTERRANEAN_GATE)))
		if(auto visit = activateCurrentGate(cb, hero, campaign))
			return visit;
	if(best)
		return advanceToward(cb, hero, *best, campaign);
	if(bold && !defending && bold->score >= adventureSettings().safety.boldScore)
		return advanceToward(cb, hero, *bold, campaign);
	if(!menace || defending)
	{
		if(risky)
			logAi->trace("HorizonsAI hero %d waits: its best objective %d at %s ends in the reach of a stronger army", hero.id.getNum(),
				risky->goal.object.getNum(), risky->goal.tile.toString());
		return defending ? std::nullopt : goHome(cb, hero, campaign, paths, strategy);
	}
	const double power = strength * multiplier;
	double respite = threats.respite(hero.visitablePos(), power);
	if(risky)
	{
		// An errand that ends no nearer to the enemy costs nothing.
		const auto stop = std::ranges::find(risky->path.nodes, 0, &CGPathNode::turns);
		if(const double after = stop == risky->path.nodes.end() ? respite : threats.respite(stop->coord, power); after < respite)
			risky.reset();
		else
			respite = after;
	}
	if(auto shelter = takeShelter(cb, hero, campaign, paths, threats, *menace, power, respite, narrow, wide))
		return shelter;
	if(!threats.endangers(cb, hero.visitablePos(), power, narrow))
		return std::nullopt;
	logAi->debug("HorizonsAI hero %d accepts the risk of hero %d of power %.0f: no safer place within a day, %s", hero.id.getNum(),
		menace->hero.getNum(), menace->strength, risky ? "so it goes on with its objective" : "and nothing else to do");
	return risky ? advanceToward(cb, hero, *risky, campaign) : std::nullopt;
}
}
