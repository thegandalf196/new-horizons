/*
 * NodeStorage.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NodeStorage.h"
#include "NewHorizonsProtectedMobility.h"

#include "CPathfinder.h"
#include "PathfinderUtil.h"
#include "PathfinderOptions.h"
#include "TurnInfo.h"

#include "../CPlayerState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapping/CMap.h"
#include "../mapping/TerrainTile.h"

void NodeStorage::initialize(const PathfinderOptions & options, const IGameInfoCallback & gameInfo)
{
	out.beginSearch();
	this->gameInfo = &gameInfo;
	player = out.hero->tempOwner;
	playerTeam = gameInfo.getPlayerTeam(player);
	useFlying = options.useFlying;
	useWaterWalking = options.useWaterWalking;
}

EPathAccessibility NodeStorage::evaluateAccessibility(
	const int3 & coord,
	const EPathfindingLayer & layer) const
{
	const TerrainTile * tile = gameInfo->getTile(coord);
	const bool isWater = tile->isWater();

	if((layer == ELayer::LAND && isWater)
		|| (layer == ELayer::SAIL && !isWater)
		|| (layer == ELayer::AIR && !useFlying)
		|| (layer == ELayer::WATER && (!isWater || !useWaterWalking)))
		return EPathAccessibility::NOT_SET;

	switch(layer.toEnum())
	{
	case ELayer::LAND:
		return PathfinderUtil::evaluateAccessibility<ELayer::LAND>(
			coord, *tile, playerTeam->fogOfWarMap, player, *gameInfo, out.hero);
	case ELayer::SAIL:
		return PathfinderUtil::evaluateAccessibility<ELayer::SAIL>(
			coord, *tile, playerTeam->fogOfWarMap, player, *gameInfo, out.hero);
	case ELayer::WATER:
		return PathfinderUtil::evaluateAccessibility<ELayer::WATER>(
			coord, *tile, playerTeam->fogOfWarMap, player, *gameInfo, out.hero);
	case ELayer::AIR:
		return PathfinderUtil::evaluateAccessibility<ELayer::AIR>(
			coord, *tile, playerTeam->fogOfWarMap, player, *gameInfo, out.hero);
	case ELayer::AVIATE:
		return PathfinderUtil::evaluateAccessibility<ELayer::AVIATE>(
			coord, *tile, playerTeam->fogOfWarMap, player, *gameInfo, out.hero);
	default:
		return EPathAccessibility::NOT_SET;
	}
}

CGPathNode * NodeStorage::getNode(const int3 & coord, const EPathfindingLayer & layer)
{
	auto * node = out.getNodeForWrite(coord, layer);
	if(!out.isCurrent(*node))
		resetTile(coord, layer, evaluateAccessibility(coord, layer));
	return node;
}

namespace
{
/// Tells which tiles around the source are already reached as cheaply as a step over land from it would.
/// A search looks at every tile from up to eight sides and mostly the first way stays the best. The rules
/// find that out last, after all other checks; none of those acts on a tile whose way does not improve.
class LandSteps
{
	const PathNodeInfo & source;
	const CPathfinderHelper & helper;
	const IGameInfoCallback & gameInfo;
	int movement = 0; ///< Left at the source for the steps of this day; none when this judges nothing.
	int limit = 0;
	/// By direction and road: nothing else of the next tile counts in the price. Negative: not asked for yet.
	std::array<std::array<int, 2>, 2> prices{{{-1, -1}, {-1, -1}}};

public:
	LandSteps(const PathNodeInfo & source, const CPathfinderHelper & helper, const IGameInfoCallback & gameInfo, EPathfindingLayer layer)
		: source(source), helper(helper), gameInfo(gameInfo)
	{
		if(layer != EPathfindingLayer::LAND || source.node->layer != EPathfindingLayer::LAND || helper.hero->inBoat()
			|| !helper.getTurnInfo()->usesNewHorizonsMovement())
			return;
		movement = source.node->moveRemains;
		limit = helper.getMaxMovePoints(EPathfindingLayer::LAND);
	}

	bool improve(const CGPathNode & node)
	{
		if(movement <= 0 || limit <= 0 || !node.reachable())
			return true;
		const auto * tile = gameInfo.getTileUnchecked(node.coord);
		auto & price = prices[node.coord.x != source.coord.x && node.coord.y != source.coord.y][tile->hasRoad()];
		if(price < 0)
			price = helper.getMovementCost(source.coord, node.coord, EPathfindingLayer::LAND, movement, true, source.tile, tile, EPathfindingLayer::LAND);
		// A step that waits for the next day is left to the rules. The sum is the one they compare.
		return movement < price || source.node->getCost() + static_cast<float>(price) / limit < node.getCost();
	}
};
}

void NodeStorage::calculateNeighbours(
	std::vector<CGPathNode *> & result,
	const PathNodeInfo & source,
	EPathfindingLayer layer,
	const PathfinderConfig * pathfinderConfig,
	const CPathfinderHelper * pathfinderHelper)
{
	NeighbourTilesVector accessibleNeighbourTiles;
	
	result.clear();
	
	pathfinderHelper->calculateNeighbourTiles(accessibleNeighbourTiles, source);
	LandSteps steps(source, *pathfinderHelper, *gameInfo, layer);

	for(auto & neighbour : accessibleNeighbourTiles)
	{
		auto * node = getNode(neighbour, layer);

		// The search is done with a locked node. Its rules turn it away as well, but only once the step is priced.
		if(node->accessible == EPathAccessibility::NOT_SET || node->locked)
			continue;

		if(steps.improve(*node))
			result.push_back(node);
	}
}

std::vector<CGPathNode *> NodeStorage::calculateTeleportations(
	const PathNodeInfo & source,
	const PathfinderConfig * pathfinderConfig,
	const CPathfinderHelper * pathfinderHelper)
{
	std::vector<CGPathNode *> neighbours;

	if(!source.isNodeObjectVisitable())
		return neighbours;

	auto accessibleExits = pathfinderHelper->getTeleportExits(source);

	for(auto & neighbour : accessibleExits)
	{
		auto * node = getNode(neighbour, newHorizonsProtectedMobility::displacementLayer(*out.hero, source.node->layer));

		if(!node->coord.isValid())
		{
			logAi->debug("Teleportation exit is blocked " + neighbour.toString());
			continue;
		}

		neighbours.push_back(node);
	}

	return neighbours;
}

NodeStorage::NodeStorage(CPathsInfo & pathsInfo, const CGHeroInstance * hero)
	:out(pathsInfo)
{
	out.hero = hero;
	out.hpos = hero->visitablePos();
}

void NodeStorage::resetTile(const int3 & tile, const EPathfindingLayer & layer, EPathAccessibility accessibility)
{
	auto * node = out.getNodeForWrite(tile, layer);
	node->update(tile, layer, accessibility);
	node->generation = out.currentGeneration;
}

std::vector<CGPathNode *> NodeStorage::getInitialNodes()
{
	auto * initialNode = getNode(out.hpos, out.hero->inBoat() ? out.hero->getBoat()->layer : out.hero->getProtectedAdventureFlightLayer());

	initialNode->turns = 0;
	initialNode->moveRemains = out.hero->movementPointsRemaining();
	initialNode->setCost(0.0);

	if(!initialNode->coord.isValid())
	{
		initialNode->coord = out.hpos;
	}

	return std::vector<CGPathNode *> { initialNode };
}

void NodeStorage::commit(CDestinationNodeInfo & destination, const PathNodeInfo & source)
{
	assert(destination.node != source.node->theNodeBefore); //two tiles can't point to each other
	destination.node->setCost(destination.cost);
	destination.node->moveRemains = destination.movementLeft;
	destination.node->turns = destination.turn;
	destination.node->theNodeBefore = source.node;
	destination.node->action = destination.action;
	destination.node->lighthouseDepartureTurn = destination.lighthouseDeparture ? destination.turn : -1;
}
