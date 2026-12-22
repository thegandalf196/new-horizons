/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AdventurePlanner.h"
#include "ArmyRefit.h"
#include "Exploration.h"
#include "GuardForecast.h"
#include "Reinforcements.h"
#include "RewardRows.h"
#include "Strategy.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/PathfinderOptions.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/Problem.h"
#include "../../lib/spells/adventure/TownPortalEffect.h"
#include "../../lib/spells/adventure/DimensionDoorEffect.h"
#include <cmath>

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

struct Invasion
{
	double priority = 0;
	std::set<ObjectInstanceID> attackers;
};

struct MapThreats
{
	std::map<ObjectInstanceID, Invasion> invasions;
	std::vector<int3> superiorArmies;
};

constexpr double battleLimit = 0.85;
/// Score of an accepted goal whose projected loss exceeds its worth: better than resting, and the
/// cheaper of two such goals first, but behind everything else a hero can do.
double lastResortScore(double loss)
{
	return 1 / (1 + loss);
}

MapThreats assessThreats(CCallback & cb, const CGHeroInstance & hero, double ourPower,
	const std::vector<const CGObjectInstance *> & visible)
{
	MapThreats result;
	const auto towns = cb.getTownsInfo();
	for(const auto * object : visible)
	{
		if(object->ID != Obj::HERO || !cb.isVisible(object->visitablePos()) || !object->getOwner().isValidPlayer()
			|| cb.getPlayerRelations(hero.getOwner(),object->getOwner()) != PlayerRelations::ENEMIES)
			continue;
		InfoAboutHero info;
		if(!cb.getHeroInfo(object,info,&hero)) continue;
		const double strength = std::max(1,info.army.getStrength())
			* enemyHeroFactor(static_cast<const CGHeroInstance *>(object)->level);
		if(strength >= battleLimit * ourPower)
			result.superiorArmies.push_back(object->visitablePos());
		for(const auto * town : towns)
		{
			const auto pos = town->visitablePos();
			const double distance = object->visitablePos().dist2d(pos);
			if(object->visitablePos().z != pos.z || distance > marchRadius) continue;
			if(town->getUpperArmy()->getArmyStrength() * 1.3 >= strength) continue;
			const double value = 18000 + 3500 * town->hallLevel() + (towns.size() == 1 ? 12000 : 0);
			auto & invasion = result.invasions[town->id];
			invasion.priority = std::max(invasion.priority,value / (1 + 0.08 * distance));
			invasion.attackers.insert(object->id);
		}
	}
	return result;
}

std::optional<Advance> recallDefender(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign,
	const CPathsInfo & paths,const std::map<ObjectInstanceID,Invasion> & invasions)
{
	if(invasions.empty()) return {};
	const auto * spell = SpellID(SpellID::TOWN_PORTAL).toSpell();
	if(!spell || !spell->isAdventure() || !hero.canCastThisSpell(spell)) return {};
	const auto & mechanics = spell->getAdventureMechanics();
	const auto * effect = mechanics.getEffectAs<TownPortalEffect>(&hero);
	if(!effect || hero.movementPointsRemaining() < effect->getMovementPointsRequired()) return {};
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
	double gain = 0;
	for(const auto & refit : planRefits(cb, town, hero, 0))
		gain += refit.gain;
	return gathering->goal.value * std::min(1.0, gain / gathering->shortfall);
}

double objectiveReward(const CGObjectInstance & obj, const CGHeroInstance & hero, CCallback & cb,
	const std::map<ObjectInstanceID,Invasion> & invasions, const std::map<MapObjectSubID,int> & ownedMines,
	const HeroCampaign & campaign, const Strategy & strategy)
{
	const bool ours = obj.getOwner() == hero.getOwner();
	const bool allied = obj.getOwner().isValidPlayer()
		&& cb.getPlayerRelations(obj.getOwner(), hero.getOwner()) != PlayerRelations::ENEMIES;
	const double row = adventureSettings().rewardFor(obj, hero.getOwner(), &hero);
	switch(obj.ID.toEnum())
	{
	case Obj::TOWN:
		if(!allied) return townWorth(cb, obj);
		if(ours && !static_cast<const CGTownInstance &>(obj).getVisitingHero())
		{
			if(const auto invasion = invasions.find(obj.id); invasion != invasions.end())
				return invasion->second.priority;
			const auto & town = static_cast<const CGTownInstance &>(obj);
			return reinforcementValue(cb, town, hero) + gatheringWorth(cb, town, hero, strategy);
		}
		return 0;
	case Obj::HERO:
		if(ours && obj.id != hero.id)
		{
			const auto & receiver = static_cast<const CGHeroInstance &>(obj);
			if(governorAtHome(receiver) && !invasions.contains(receiver.getVisitedTown()->id)) return 0;
			if(const auto delivery = planDelivery(hero,receiver,cb.getCalendar().getCurrentDay()))
				return std::min(7000.0,delivery->value);
		}
		// A hostile visitor shares the town encounter. Offering a second, cheaper
		// fight here bypasses the town's garrison and fortification estimate.
		if(!allied)
		{
			for(const auto * occupant : cb.getVisitableObjs(obj.visitablePos(), false))
				if(occupant->ID == Obj::TOWN && occupant->visitablePos() == obj.visitablePos())
					return 0;
		}
		return allied ? 0 : row;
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
				return reinforcementValue(cb, *dwelling, hero);
		return allied ? 0 : row;
	case Obj::SUBTERRANEAN_GATE:
		return unexploredGate(obj, cb, hero, campaign) ? row : 0;
	// A tent records the visiting player, not the hero: one visit opens its gates for all of them.
	case Obj::KEYMASTER: return row > 0 ? std::max(row, strategy.keyWorth(obj)) : 0;
	default: return row;
	}
}

std::optional<Candidate> objectCandidate(const CGObjectInstance & obj, double reward, double strength,
	const CGHeroInstance & hero, CCallback & cb, const CPathsInfo & paths, const HeroCampaign & campaign, const Strategy & strategy)
{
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
	const auto opposition = friendly ? Opposition{} : assessOpposition(obj, hero, cb);
	double factor = opposition.lossFactor;
	double danger = opposition.expected;
	CGPath path;
	const auto guarding = cb.getGuardingCreatures(pos, &hero);
	const bool accessible = paths.getPath(path, pos);
	for(const auto * guard : guarding)
	{
		if(!cb.isVisible(guard)) return {};
		if(guard == &obj) continue;
		const auto [guardPower, largest, guardFactor] = assessOpposition(*guard, hero, cb);
		if(guardPower > 0) factor = (danger * factor + guardPower * guardFactor) / (danger + guardPower);
		danger += guardPower;
		if(!accessible && path.nodes.empty())
			paths.getPath(path, guard->visitablePos());
	}
	if(!routeAllowed(path, campaign)) return {};
	if(friendly && obj.ID == Obj::HERO)
	{
		if(path.lastNode().turns != 0) return {};
		const auto delivery = planDelivery(hero,static_cast<const CGHeroInstance &>(obj),cb.getCalendar().getCurrentDay(),path.lastNode().moveRemains);
		if(!delivery) return {};
		reward = std::min(reward,delivery->value);
	}
	// Beating an enemy army or taking a held town is worth more the more it removes.
	if(!friendly && (obj.ID == Obj::HERO || obj.ID == Obj::TOWN))
		reward = conquestReward(reward,danger);
	const double heroPower = strength * std::max(1.0, hero.getHeroStrength());
	const double ratio = danger / heroPower;
	// A blocker counts for what it opens once the hero has the power its goal requires, whoever
	// else stands guard over it. Below that it keeps its own small reward, so a large prize never
	// makes a close fight look acceptable.
	const auto * goal = strategy.goalFor(obj.id);
	const bool pursued = goal && goal->kind == Goal::Kind::OPEN_BLOCKER && Strategy::within(*goal, heroPower)
		&& heroPower >= 2 * danger;
	if(pursued)
		reward = std::max(reward, goal->value);
	const double loss = std::min(strength, strength * ratio * ratio * factor);
	if(danger > 0)
		logAi->debug("HorizonsAI guard choice hero %d objective %d kind %d at %s reward %.0f days %.2f danger %.0f projected loss %.0f safety ratio %.2f",
			hero.id.getNum(),obj.id.getNum(),obj.ID.getNum(),pos.toString(),reward,path.lastNode().getCost(),danger,loss,ratio);
	if(ratio >= battleLimit) return {};
	const double travel = path.lastNode().getCost();
	double score = (reward - 0.8 * loss) / (0.6 + travel);
	if(score <= 0 && pursued) score = lastResortScore(loss);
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

void scoreContinuations(std::vector<Candidate> & options, double strength, double multiplier)
{
	std::stable_sort(options.begin(), options.end(), [](const Candidate & a, const Candidate & b){ return a.score > b.score; });
	const auto count = std::min<size_t>(8, options.size());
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
			if(days > 3 || later.danger >= battleLimit * remaining * multiplier) continue;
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
	// An enemy's skills stay hidden; its level stands in for them. Level 5 matches the old flat estimate.
	return std::clamp(1.1 + 0.03 * level, 1.25, 2.0);
}

double conquestReward(double base, double defeatedStrength)
{
	return base + 0.6 * std::max(0.0,defeatedStrength);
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
	auto previous = hero.visitablePos();
	for(auto it = std::next(best.path.nodes.rbegin()); it != best.path.nodes.rend(); ++it)
	{
		if(it->turns || it->layer != result.layer || it->isTeleportAction() || campaign.crossed.contains({previous,it->coord})) break;
		result.steps.push_back(it->coord);
		previous = it->coord;
		if(it->action != EPathNodeAction::NORMAL || !cb.getVisitableObjs(it->coord,false).empty())
		{
			const auto next = std::next(it);
			if(next != best.path.nodes.rend() && next->isTeleportAction()) result.teleportExit = next->coord;
			break;
		}
	}
	return result.steps.empty() ? std::nullopt : std::optional<Advance>(std::move(result));
}

std::optional<Advance> planRendezvous(CCallback & cb, const CGHeroInstance & hero, const CGHeroInstance & other,
	const HeroCampaign & campaign, double worth)
{
	CPathsInfo paths(cb.getMapSize(), &hero);
	auto config = std::make_shared<SingleHeroPathfinderConfig>(paths, cb, &hero);
	config->options.turnLimit = 5;
	cb.calculatePaths(config);
	const Destination goal{other.id, other.visitablePos()};
	CGPath path;
	if(!paths.getPath(path, goal.tile) || !routeAllowed(path, campaign))
		return std::nullopt;
	for(const auto & node : path.nodes)
		if(node.action == EPathNodeAction::BATTLE || node.action == EPathNodeAction::TELEPORT_BATTLE)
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

bool holdsThreatenedTown(CCallback & cb, const CGHeroInstance & hero)
{
	const auto * station = hero.getVisitedTown();
	return station && assessThreats(cb, hero, fieldPower(hero), cb.getAllVisitableObjs()).invasions.contains(station->id);
}

std::optional<Advance> planAdventure(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign, const Strategy & strategy)
{
	CPathsInfo paths(cb.getMapSize(), &hero);
	auto config = std::make_shared<SingleHeroPathfinderConfig>(paths, cb, &hero);
	config->options.turnLimit = 5;
	cb.calculatePaths(config);
	const auto visible = cb.getAllVisitableObjs();
	const auto strength = fieldStrength(hero);
	const auto threats = assessThreats(cb, hero, strength * std::max(1.0, hero.getHeroStrength()), visible);
	const auto & invasions = threats.invasions;
	const auto * station = hero.getVisitedTown();
	const bool defending = station && invasions.contains(station->id);
	if(!defending)
		if(auto recall = recallDefender(cb,hero,campaign,paths,invasions)) return recall;
	std::map<MapObjectSubID,int> ownedMines;
	for(const auto * obj : visible)
		if(obj->ID == Obj::MINE && obj->getOwner() == hero.getOwner()) ++ownedMines[obj->subID];
	std::vector<Candidate> options;
	for(const auto * object : visible)
	{
		if(defending && !invasions.at(station->id).attackers.contains(object->id)) continue;
		const double reward = objectiveReward(*object, hero, cb, invasions, ownedMines, campaign, strategy);
		if(auto option = objectCandidate(*object, reward, strength, hero, cb, paths, campaign, strategy))
		{
			if(defending && (option->path.lastNode().turns || invasions.at(station->id).attackers.size() > 1)) continue;
			options.push_back(std::move(*option));
		}
	}
	scoreContinuations(options,strength,std::max(1.0,hero.getHeroStrength()));
	if(!defending)
	{
		if(auto scout = exploreFrontiers(cb, hero, paths, campaign, threats.superiorArmies))
			options.push_back({scout->goal, std::move(scout->path), 0, 0, 0, scout->score});
	}
	const Candidate * best = nullptr;
	for(auto & option : options)
	{
		if(option.goal == campaign.objective)
			option.score *= 1.15;
		if(!best || option.score > best->score || (option.score == best->score && option.goal < best->goal))
			best = &option;
	}
	if(!defending && (!best || best->score < adventureSettings().value(Obj::SUBTERRANEAN_GATE)))
		if(auto visit = activateCurrentGate(cb, hero, campaign))
			return visit;
	return best ? advanceToward(cb, hero, *best, campaign) : std::nullopt;
}
}
