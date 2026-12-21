/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AdventurePlanner.h"
#include "Exploration.h"
#include "GuardForecast.h"
#include "Reinforcements.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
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

double fieldStrength(const CGHeroInstance & hero)
{
	double result = 0;
	for(const auto & [slot, stack] : hero.Slots())
	{
		const auto efficiency = newHorizonsHeroes::stackLeadershipEfficiency(&hero,
			stack->getCreatureID(), stack->getCount(), &hero);
		result += stack->getPower() * std::sqrt(efficiency);
	}
	return std::max(1.0, result);
}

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
/// Safety ratio below which an otherwise idle hero clears a blocker whose own
/// reward does not cover its projected loss.
constexpr double breakoutLimit = 0.5;

/// Wandering guards and hostile garrisons close passages. The pathfinder ends a
/// route at them, so the land behind them never contributes to their value.
bool blocksPassage(const CGObjectInstance & obj)
{
	return obj.ID == Obj::MONSTER || obj.ID == Obj::GARRISON || obj.ID == Obj::GARRISON2;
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

double objectiveReward(const CGObjectInstance & obj, const CGHeroInstance & hero, CCallback & cb,
	const std::map<ObjectInstanceID,Invasion> & invasions, const std::map<MapObjectSubID,int> & ownedMines,
	const HeroCampaign & campaign)
{
	const bool ours = obj.getOwner() == hero.getOwner();
	const bool allied = obj.getOwner().isValidPlayer()
		&& cb.getPlayerRelations(obj.getOwner(), hero.getOwner()) != PlayerRelations::ENEMIES;
	switch(obj.ID.toEnum())
	{
	case Obj::TOWN:
		if(!allied) return 20000;
		if(ours && !static_cast<const CGTownInstance &>(obj).getVisitingHero())
		{
			if(const auto invasion = invasions.find(obj.id); invasion != invasions.end())
				return invasion->second.priority;
			return reinforcementValue(cb, static_cast<const CGTownInstance &>(obj), hero);
		}
		return 0;
	case Obj::HERO:
		if(ours && obj.id != hero.id)
		{
			const auto & receiver = static_cast<const CGHeroInstance &>(obj);
			if(const auto * town = receiver.getVisitedTown(); town && newHorizonsEstates::stewardedTown(receiver) == town
				&& !invasions.contains(town->id)) return 0;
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
		return allied ? 0 : 14000;
	case Obj::MINE:
	{
		if(allied) return 0;
		// The first source solves a shortage. Additional mines of the same
		// resource have diminishing value, especially when rival scouts keep
		// trading ownership and our treasury already holds weeks of output.
		const auto owned = ownedMines.find(obj.subID);
		if(owned == ownedMines.end()) return 4200;
		const auto & mine = static_cast<const CGMine &>(obj);
		const bool surplus = !mine.isAbandoned() && cb.getResourceAmount(mine.producedResource)
			>= 14 * static_cast<int>(std::max(1u,mine.producedQuantity));
		return 4200.0 / (1 + owned->second * (surplus ? 2.0 : 0.5));
	}
	case Obj::ARTIFACT: return 3000;
	case Obj::RESOURCE: return 900;
	case Obj::TREASURE_CHEST: return 1600;
	case Obj::CAMPFIRE: return 800;
	case Obj::MONSTER: return 400;
	case Obj::GARRISON: case Obj::GARRISON2:
	{
		// An empty or friendly garrison is passable and needs no visit.
		const auto * troops = dynamic_cast<const CArmedInstance *>(&obj);
		return allied || !troops || !troops->stacksCount() ? 0 : 400;
	}
	case Obj::CREATURE_GENERATOR1: case Obj::CREATURE_GENERATOR2:
	case Obj::CREATURE_GENERATOR3: case Obj::CREATURE_GENERATOR4:
		if(ours)
			if(const auto * dwelling = dynamic_cast<const CGDwelling *>(&obj))
				return reinforcementValue(cb, *dwelling, hero);
		return allied ? 0 : 2500;
	case Obj::SUBTERRANEAN_GATE:
		return unexploredGate(obj, cb, hero, campaign) ? unexploredGateReward : 0;
	// A tent records the visiting player, not the hero: one visit opens its gates for all of them.
	case Obj::KEYMASTER: return obj.wasVisited(hero.getOwner()) ? 0 : 1100;
	case Obj::STABLES: case Obj::MERCENARY_CAMP:
	case Obj::STAR_AXIS: case Obj::GARDEN_OF_REVELATION: return obj.wasVisited(&hero) ? 0 : 1100;
	default: return 0;
	}
}

double opponentStrength(const CGObjectInstance & obj, const CGHeroInstance & hero, CCallback & cb, double & factor)
{
	if(obj.ID == Obj::HERO)
	{
		InfoAboutHero info;
		if(cb.getHeroInfo(&obj, info, &hero))
			return std::max(0, info.army.getStrength()) * enemyHeroFactor(static_cast<const CGHeroInstance &>(obj).level);
	}
	if(obj.ID == Obj::TOWN)
	{
		InfoAboutTown info;
		if(cb.getTownInfo(&obj, info, &hero))
		{
			double defenders = std::max(0,info.army.getStrength());
			// Town info describes the upper army. A visible visiting hero
			// can also defend the entrance before the town is captured.
			for(const auto * occupant : cb.getVisitableObjs(obj.visitablePos(),false))
			{
				if(occupant->ID != Obj::HERO || !occupant->getOwner().isValidPlayer()
					|| cb.getPlayerRelations(hero.getOwner(),occupant->getOwner()) != PlayerRelations::ENEMIES) continue;
				InfoAboutHero defender;
				if(cb.getHeroInfo(occupant,defender,&hero))
					defenders += enemyHeroFactor(static_cast<const CGHeroInstance *>(occupant)->level) * std::max(0,defender.army.getStrength());
			}
			return defenders * (1 + 0.2 * std::max(0,info.fortLevel));
		}
	}
	if(obj.ID == Obj::MONSTER || obj.ID == Obj::MINE || obj.ID == Obj::GARRISON || obj.ID == Obj::GARRISON2
		|| obj.ID == Obj::CREATURE_GENERATOR1 || obj.ID == Obj::CREATURE_GENERATOR4
		|| obj.ID == Obj::CREATURE_GENERATOR2 || obj.ID == Obj::CREATURE_GENERATOR3)
	{
		const auto * guards = dynamic_cast<const CArmedInstance *>(&obj);
		if(guards && guards->stacksCount())
		{
			const auto forecast = forecastGuard(hero, hero, *guards);
			factor = forecast.lossFactor;
			return static_cast<double>(forecast.visibleStrength);
		}
	}
	return 0;
}

std::optional<Candidate> objectCandidate(const CGObjectInstance & obj, double reward, double strength,
	const CGHeroInstance & hero, CCallback & cb, const CPathsInfo & paths, const HeroCampaign & campaign)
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
	double factor = 1;
	double danger = friendly ? 0 : opponentStrength(obj, hero, cb, factor);
	CGPath path;
	const auto guarding = cb.getGuardingCreatures(pos, &hero);
	const bool accessible = paths.getPath(path, pos);
	for(const auto * guard : guarding)
	{
		if(!cb.isVisible(guard)) return {};
		if(guard == &obj) continue;
		double guardFactor = 1;
		const auto guardPower = opponentStrength(*guard, hero, cb, guardFactor);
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
	const double loss = std::min(strength, strength * ratio * ratio * factor);
	if(danger > 0)
		logAi->debug("HorizonsAI guard choice hero %d objective %d kind %d at %s reward %.0f days %.2f danger %.0f projected loss %.0f safety ratio %.2f",
			hero.id.getNum(),obj.id.getNum(),obj.ID.getNum(),pos.toString(),reward,path.lastNode().getCost(),danger,loss,ratio);
	if(ratio >= battleLimit) return {};
	const double travel = path.lastNode().getCost();
	const double score = (reward - 0.8 * loss) / (0.6 + travel);
	// A non-positive score is kept only as a breakout: planAdventure uses it
	// when nothing else, including scouting, is worth a move.
	if(score <= 0 && !(blocksPassage(obj) && ratio < breakoutLimit)) return {};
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
	const HeroCampaign & campaign)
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
	return advanceToward(cb, hero, Candidate{goal, std::move(path), 0, 0, 0, 1}, campaign);
}

/// Every reward and frontier this side of the remaining guards is used up. Resting would
/// repeat daily: the guards grow and keep their projected loss above their own reward.
/// The cheapest beatable one is cleared instead.
const Candidate * cheapestBreakout(const std::vector<Candidate> & breakouts)
{
	const auto cheapest = std::ranges::min_element(breakouts, {}, [](const Candidate & option)
	{
		return std::pair(option.loss, option.path.lastNode().getCost());
	});
	return cheapest == breakouts.end() ? nullptr : &*cheapest;
}

std::optional<Advance> planAdventure(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign)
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
	std::vector<Candidate> options, breakouts;
	for(const auto * object : visible)
	{
		if(defending && !invasions.at(station->id).attackers.contains(object->id)) continue;
		const double reward = objectiveReward(*object, hero, cb, invasions, ownedMines, campaign);
		if(auto option = objectCandidate(*object, reward, strength, hero, cb, paths, campaign))
		{
			if(defending && (option->path.lastNode().turns || invasions.at(station->id).attackers.size() > 1)) continue;
			(option->score > 0 ? options : breakouts).push_back(std::move(*option));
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
	if(!defending && (!best || best->score < unexploredGateReward))
		if(auto visit = activateCurrentGate(cb, hero, campaign))
			return visit;
	if(!best && !defending)
		best = cheapestBreakout(breakouts);
	return best ? advanceToward(cb, hero, *best, campaign) : std::nullopt;
}
}
