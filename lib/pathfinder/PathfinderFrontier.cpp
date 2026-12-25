/*
 * PathfinderFrontier.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CPathfinder.h"

#include "INodeStorage.h"
#include "PathfinderOptions.h"
#include "PathfindingRules.h"
#include "../callback/IGameInfoCallback.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorFactionPrograms.h"
#include "../spells/NewHorizonsMagic.h"

#include <limits>

void CPathfinder::push(CGPathNode * node)
{
	if(node && !node->inPQ())
	{
		node->pq = &this->pq;
		auto handle = pq.push(node);
		node->pqHandle = handle;
	}
}

CGPathNode * CPathfinder::topAndPop()
{
	auto * node = pq.top();

	pq.pop();
	node->pq = nullptr;
	return node;
}

void CPathfinder::calculatePaths(std::optional<int3> stopAt)
{
	begin();
	int counter = 0;
	while(!pq.empty())
	{
		counter++;
		settleNearest();
		if(stopAt && source.node->coord == *stopAt)
			return;
		expandSource();
	}
	logAi->trace("CPathfinder finished with %s iterations", std::to_string(counter));
}

bool CPathfinder::step()
{
	if(pq.empty())
		return false;
	settleNearest();
	expandSource();
	return true;
}

float CPathfinder::frontier() const
{
	return pq.empty() ? std::numeric_limits<float>::max() : pq.top()->getCost();
}

void CPathfinder::begin()
{
	//logGlobal->info("Calculating paths for hero %s (address  %d) of player %d", hero->name, hero , hero->tempOwner);

	//initial tile - set cost on 0 and add to the queue
	std::vector<CGPathNode *> initialNodes = config->nodeStorage->getInitialNodes();

	for(auto * initialNode : initialNodes)
	{
		if(!gameInfo.isInTheMap(initialNode->coord)/* || !gameInfo.getMap().isInTheMap(dest)*/) //check input
		{
			logGlobal->error("CgameInfo::calculatePaths: Hero outside the gameInfo.map? How dare you...");
			throw std::runtime_error("Wrong checksum");
		}

		source.setNode(gameInfo, initialNode);
		auto * hlp = config->getOrCreatePathfinderHelper(source, gameInfo);
		if(hlp->isHeroPatrolLocked())
			continue;

		pq.push(initialNode);
	}
}

void CPathfinder::settleNearest()
{
	source.setNode(gameInfo, topAndPop());
	source.node->locked = true;
}

void CPathfinder::expandSource()
{
	int movement = source.node->moveRemains;
	uint8_t turn = source.node->turns;
	float cost = source.node->getCost();

	auto * hlp = config->getOrCreatePathfinderHelper(source, gameInfo);
	hlp->updateTurnInfo(turn);
	if(movement == 0)
	{
		if(turn >= hlp->options.turnLimit)
			return;
		hlp->updateTurnInfo(++turn);
		movement = hlp->getMaxMovePoints(source.node->layer);
		if(!hlp->passOneTurnLimitCheck(source))
			return;
	}

	source.isInitialPosition = hlp->hero && source.nodeHero == hlp->hero;
	if(hlp->hero)
		source.updateInfo(hlp, gameInfo);

	hlp->beginExpansion(source.node);
	expandNeighbours(hlp, turn, movement, cost);
	hlp->endExpansion();

	//just add all passable teleport exits
	hlp = config->getOrCreatePathfinderHelper(source, gameInfo);
	hlp->updateTurnInfo(turn);

	/// For now we disable teleports usage for patrol movement
	/// VCAI not aware about patrol and may stuck while attempt to use teleport
	if(!hlp->hero || hlp->patrolState == CPathfinderHelper::PATROL_RADIUS)
		return;

	auto teleportationNodes = config->nodeStorage->calculateTeleportations(source, config.get(), hlp);
	const auto * sourceTown = dynamic_cast<const CGTownInstance *>(source.nodeObject);
	const bool newHorizonsCastleGate = sourceTown && newHorizonsMagic::rulesActive(gameInfo.getMagicRules())
		&& newHorizonsTownGate::connects(*sourceTown);
	for(CGPathNode * teleportNode : teleportationNodes)
	{
		if(teleportNode->locked)
			continue;
		/// TODO: We may consider use invisible exits on FoW border in future
		/// Useful for AI when at least one tile around exit is visible and passable
		/// Objects are usually visible on FoW border anyway so it's not cheating.
		///
		/// For now it's disabled as it's will cause crashes in movement code.
		if(teleportNode->accessible == EPathAccessibility::BLOCKED)
			continue;

		destination.setNode(gameInfo, teleportNode);
		const bool spendsCastleGateMovement = newHorizonsCastleGate
			&& config->nodeStorage->isObjectTeleportation(teleportNode);
		destination.turn = turn;
		destination.movementLeft = spendsCastleGateMovement ? newHorizonsGovernors::portalKeptMovement(*sourceTown, movement) : movement;
		destination.cost = cost;
		if(spendsCastleGateMovement)
			destination.cost += static_cast<float>(movement - destination.movementLeft) / hlp->getMaxMovePoints(source.node->layer);

		if(destination.isBetterWay())
		{
			destination.action = getTeleportDestAction();
			config->nodeStorage->commit(destination, source);

			if(destination.node->action == EPathNodeAction::TELEPORT_NORMAL)
				push(destination.node);
		}
	}
}

void CPathfinder::expandNeighbours(CPathfinderHelper * hlp, uint8_t turn, int movement, float cost)
{
	//add accessible neighbouring nodes to the queue
	for(EPathfindingLayer layer = EPathfindingLayer::LAND; layer < EPathfindingLayer::NUM_LAYERS; layer.advance(1))
	{
		hlp->updateTurnInfo(turn);
		if(!hlp->isLayerAvailable(layer))
			continue;

		config->nodeStorage->calculateNeighbours(neighbourNodes, source, layer, config.get(), hlp);

		for(CGPathNode * neighbour : neighbourNodes)
		{
			destination.setNode(gameInfo, neighbour);
			hlp = config->getOrCreatePathfinderHelper(destination, gameInfo);
			hlp->updateTurnInfo(turn);

			if(!hlp->isPatrolMovementAllowed(neighbour->coord))
				continue;

			/// Check transition without tile accessibility rules
			if(source.node->layer != neighbour->layer && !isLayerTransitionPossible())
				continue;

			destination.turn = turn;
			destination.movementLeft = movement;
			destination.cost = cost;
			if(hlp->hero)
				destination.updateInfo(hlp, gameInfo);
			destination.isGuardianTile = destination.guarded && isDestinationGuardian();

			for(const auto & rule : config->rules)
			{
				rule->process(source, destination, config.get(), hlp);

				if(destination.blocked)
					break;
			}

			if(!destination.blocked)
				push(destination.node);

		} //neighbours loop
	}
}
