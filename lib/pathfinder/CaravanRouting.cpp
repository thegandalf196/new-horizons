/*
 * CaravanRouting.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "CaravanRouting.h"

#include "CPathfinder.h"
#include "INodeStorage.h"
#include "NewHorizonsMovement.h"
#include "PathfinderOptions.h"
#include "PathfindingRules.h"
#include "TurnInfo.h"

#include "../IGameSettings.h"
#include "../RoadHandler.h"
#include "../caravan/Caravan.h"
#include "../caravan/GovernorCaravanProjects.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../gameState/CGameState.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapObjects/Quest.h"
#include "../mapping/CMap.h"

#include <algorithm>
#include <unordered_map>

CPathfinderHelper::CPathfinderHelper(
	const IGameInfoCallback & gameInfo, PlayerColor owner, const PathfinderOptions & options)
	: gameInfo(gameInfo)
	, patrolState(PATROL_NONE)
	, turn(0)
	, owner(owner)
	, hero(nullptr)
	, options(options)
	, canCastFly(false)
	, canCastWaterWalk(false)
	, whirlpoolProtection(false)
{
}

namespace
{
class CaravanMovementCost
{
	const CGameState & gameState;
	const ObjectInstanceID sponsor;
	const PlayerColor owner;
	const bool newHorizons;
	const int baseCost;

public:
	CaravanMovementCost(const CGameState & gameState, ObjectInstanceID sponsor, PlayerColor owner)
		: gameState(gameState)
		, sponsor(sponsor)
		, owner(owner)
		, newHorizons(newHorizonsHeroes::usesRules(gameState.getHeroCapabilityRules()))
		, baseCost(gameState.getSettings().getInteger(EGameSettings::HEROES_MOVEMENT_COST_BASE))
	{
	}

	int step(int3 position, const TerrainTile & from, const TerrainTile & to, bool diagonal) const
	{
		const bool road = from.hasRoad() && to.hasRoad();
		const int terrainCost = from.getTerrain()->moveCost;
		if(newHorizons)
		{
			// Caravan budgets use the classic map-point scale (100 points per ordinary step).
			constexpr int movementPointScale = 10;
			const bool desert = from.getTerrainID() == ETerrainId::SAND;
			const bool ordinaryTerrain = !desert && terrainCost <= baseCost;
			const int cost = movementPointScale * newHorizonsMovement::stepCost(diagonal, ordinaryTerrain, desert, road);
			const int ordinary = movementPointScale * newHorizonsMovement::stepCost(diagonal, true, false, road);
			return caravans::governorTerrainCost(gameState, sponsor, owner, position, cost, ordinary);
		}

		const int cost = road ? from.getRoad()->movementCost : std::max(baseCost, terrainCost);
		const int original = diagonal ? static_cast<int>(cost * M_SQRT2) : cost;
		const int ordinary = road ? original : (diagonal ? static_cast<int>(baseCost * M_SQRT2) : baseCost);
		return caravans::governorTerrainCost(gameState, sponsor, owner, position, original, ordinary);
	}
};

bool isHostile(const CGameState & gameState, const CGObjectInstance & object, PlayerColor owner)
{
	return gameState.getPlayerRelations(owner, object.getOwner()) == PlayerRelations::ENEMIES;
}

bool canEnterObject(const CGameState & gameState, const CGObjectInstance & object, PlayerColor owner, bool finalTile)
{
	if(object.ID == Obj::HERO)
		return !isHostile(gameState, object, owner);
	if(object.ID == Obj::TOWN)
	{
		const auto * town = dynamic_cast<const CGTownInstance *>(&object);
		return finalTile && caravans::isFriendlyTown(gameState, owner, town) && caravans::isTownGarrisonAvailable(*town);
	}
	if(object.ID == Obj::GARRISON || object.ID == Obj::GARRISON2)
		return !(object.getOwner().isValidPlayer() && isHostile(gameState, object, owner)) && object.passableFor(owner);
	if(object.ID == Obj::EVENT || object.ID == Obj::SUBTERRANEAN_GATE)
		return true;

	// Claimable, toll and hero-specific quest obstacles require an adventuring hero.
	const auto * source = object.asQuestSource();
	const auto * quest = source ? source->getActiveQuest() : nullptr;
	return source && source->requiresQuestToPass() && !object.isBlockedVisitable()
		&& (!quest || quest->missionKind == EQuestMission::KEYMASTER) && object.passableFor(owner);
}

bool canEnterTile(const CGameState & gameState, const IGameInfoCallback & known, int3 position, PlayerColor owner, bool finalTile)
{
	const auto & tile = *known.getTileUnchecked(position);
	if(!gameState.isVisibleFor(position, owner) || !tile.isLand() || !tile.getTerrain()->isPassable())
		return false;

	for(const auto objectID : tile.blockingObjects)
		if(!vstd::contains(tile.visitableObjects, objectID))
			return false;

	for(const auto objectID : tile.visitableObjects)
	{
		const auto * object = known.getObjInstance(objectID);
		if(!object || !canEnterObject(gameState, *object, owner, finalTile))
			return false;
	}

	return std::ranges::none_of(known.getGuardingCreatures(position), [&](const auto * guard)
	{
		return isHostile(gameState, *guard, owner);
	});
}

const CGSubterraneanGate * findGate(const IGameInfoCallback & known, const TerrainTile & tile)
{
	for(const auto objectID : tile.visitableObjects)
		if(const auto * gate = dynamic_cast<const CGSubterraneanGate *>(known.getObjInstance(objectID)))
			return gate;
	return nullptr;
}

struct CaravanPathNode : CGPathNode
{
	int stepCost = 0;
	int remaining = 0;
	int64_t elapsed = 0;
};

class CaravanPathSearch final : public INodeStorage, public IPathfindingRule
{
	struct Edge
	{
		CaravanPathNode * node;
		int cost;
		bool crossesGate;
	};

	const CGameState & gameState;
	const IGameInfoCallback & known;
	const PlayerColor owner;
	const int3 from;
	const int3 to;
	const int dailyMovement;
	const CaravanMovementCost movement;
	std::unordered_map<int3, CaravanPathNode> nodes;
	boost::container::static_vector<Edge, 8> edges;

	CaravanPathNode & nodeAt(int3 position)
	{
		auto [entry, inserted] = nodes.try_emplace(position);
		if(inserted)
		{
			const bool accessible = canEnterTile(gameState, known, position, owner, position == to);
			entry->second.update(position, ELayer::LAND,
				accessible ? EPathAccessibility::ACCESSIBLE : EPathAccessibility::BLOCKED);
		}
		return entry->second;
	}

	std::optional<int3> gateExit(const CGSubterraneanGate & gate) const
	{
		if(!gameState.getSettings().getBoolean(EGameSettings::PATHFINDER_USE_MONOLITH_TWO_WAY)
			|| !known.isTeleportEntrancePassable(&gate, owner))
			return std::nullopt;
		for(const auto id : known.getTeleportChannelExits(gate.channel, owner))
		{
			const auto * exit = known.getObjInstance(id);
			if(exit && exit->id != gate.id && exit->ID == Obj::SUBTERRANEAN_GATE)
				return exit->visitablePos();
		}
		return std::nullopt;
	}

public:
	CaravanPathSearch(const CGameState & gameState, const IGameInfoCallback & known, PlayerColor owner, int3 from, int3 to, int dailyMovement,
		ObjectInstanceID sponsor)
		: gameState(gameState)
		, known(known)
		, owner(owner)
		, from(from)
		, to(to)
		, dailyMovement(dailyMovement)
		, movement(gameState, sponsor, owner)
	{
	}

	void initialize(const PathfinderOptions &, const IGameInfoCallback &) override {}

	std::vector<CGPathNode *> getInitialNodes() override
	{
		auto & start = nodeAt(from);
		start.setCost(0);
		start.turns = 0;
		start.moveRemains = 1;
		start.remaining = dailyMovement;
		return {&start};
	}

	void calculateNeighbours(std::vector<CGPathNode *> & result, const PathNodeInfo & source,
		EPathfindingLayer, const PathfinderConfig *, const CPathfinderHelper * helper) override
	{
		result.clear();
		edges.clear();
		NeighbourTilesVector neighbours;
		helper->calculateNeighbourTiles(neighbours, source);
		for(const auto position : neighbours)
		{
			auto & adjacent = nodeAt(position);
			if(adjacent.accessible != EPathAccessibility::ACCESSIBLE || !helper->canMoveBetween(source.coord, position))
				continue;

			const auto & tile = *known.getTileUnchecked(position);
			const auto * gate = findGate(known, tile);
			const auto destination = gate ? gateExit(*gate) : std::optional<int3>(position);
			if(!destination)
				continue;
			auto & node = nodeAt(*destination);
			if(node.locked || node.accessible != EPathAccessibility::ACCESSIBLE)
				continue;
			const bool diagonal = source.coord.x != position.x && source.coord.y != position.y;
			const int cost = movement.step(source.coord, *source.tile, tile, diagonal);
			if(cost <= 0 || cost > dailyMovement)
				continue;
			edges.push_back({&node, cost, gate != nullptr});
			result.push_back(&node);
		}
	}

	std::vector<CGPathNode *> calculateTeleportations(const PathNodeInfo &,
		const PathfinderConfig *, const CPathfinderHelper *) override
	{
		return {};
	}

	void process(const PathNodeInfo & source, CDestinationNodeInfo & destination,
		const PathfinderConfig * config, CPathfinderHelper *) const override
	{
		const auto & previous = *static_cast<const CaravanPathNode *>(source.node);
		const auto edge = std::ranges::find_if(edges, [&](const Edge & candidate)
		{
			return candidate.node == destination.node;
		});
		assert(edge != edges.end());
		const bool fitsToday = edge->cost <= previous.remaining;
		const int64_t elapsed = previous.elapsed + (fitsToday ? 0 : previous.remaining) + edge->cost;

		auto & node = *static_cast<CaravanPathNode *>(destination.node);
		if(node.reachable() && elapsed >= node.elapsed)
		{
			destination.blocked = true;
			return;
		}
		node.elapsed = elapsed;
		node.remaining = (fitsToday ? previous.remaining : dailyMovement) - edge->cost;
		node.stepCost = edge->cost;
		destination.action = edge->crossesGate ? EPathNodeAction::TELEPORT_NORMAL : EPathNodeAction::NORMAL;
		config->nodeStorage->commit(destination, source);
	}

	void commit(CDestinationNodeInfo & destination, const PathNodeInfo & source) override
	{
		auto & node = *static_cast<CaravanPathNode *>(destination.node);
		// The queue uses one uniform movement profile. Movement-day bookkeeping stays
		// in CaravanPathNode so its route length is independent of hero turn counters.
		node.setCost(static_cast<float>(node.elapsed), false);
		node.turns = 0;
		node.moveRemains = 1;
		node.theNodeBefore = source.node;
		node.action = destination.action;
	}

	std::optional<std::vector<CaravanRouteStep>> route() const
	{
		const auto end = nodes.find(to);
		if(end == nodes.end() || !end->second.locked)
			return std::nullopt;
		std::vector<CaravanRouteStep> steps;
		for(const CGPathNode * node = &end->second; node->theNodeBefore; node = node->theNodeBefore)
			steps.push_back({node->coord, static_cast<const CaravanPathNode *>(node)->stepCost});
		std::reverse(steps.begin(), steps.end());
		return steps;
	}
};

class CaravanPathfinderConfig final : public PathfinderConfig
{
	CPathfinderHelper helper;

public:
	CaravanPathfinderConfig(const IGameInfoCallback & known, PlayerColor owner, std::shared_ptr<CaravanPathSearch> search)
		: PathfinderConfig(search, known, {search})
		, helper(known, owner, options)
	{
	}

	CPathfinderHelper * getOrCreatePathfinderHelper(const PathNodeInfo &, const IGameInfoCallback &) override
	{
		return &helper;
	}
};
}

std::optional<std::vector<CaravanRouteStep>> findCaravanRoute(
	const CGameState & gameState, PlayerColor owner, int3 from, int3 to, int dailyMovement,
	ObjectInstanceID governorSponsor, const IGameInfoCallback * known)
{
	const IGameInfoCallback & map = known ? *known : gameState;
	if(dailyMovement <= 0 || !owner.isValidPlayer() || !gameState.getPlayerTeam(owner)
		|| !gameState.isInTheMap(from) || !gameState.isInTheMap(to)
		|| !gameState.isVisibleFor(from, owner) || !canEnterTile(gameState, map, to, owner, true))
		return std::nullopt;
	if(!map.getTileUnchecked(from)->entrableTerrain(true, false))
		return std::nullopt;
	if(from == to)
		return std::vector<CaravanRouteStep>{};

	auto search = std::make_shared<CaravanPathSearch>(gameState, map, owner, from, to, dailyMovement, governorSponsor);
	CPathfinder pathfinder(map, std::make_shared<CaravanPathfinderConfig>(map, owner, search));
	pathfinder.calculatePaths(to);
	return search->route();
}

int estimateCaravanRouteDays(std::span<const CaravanRouteStep> route, int dailyMovement)
{
	int days = 0;
	int remaining = 0;
	for(const auto & step : route)
	{
		if(step.cost <= 0 || step.cost > dailyMovement)
			return 0;
		if(step.cost > remaining)
		{
			++days;
			remaining = dailyMovement;
		}
		remaining -= step.cost;
	}
	return days;
}
