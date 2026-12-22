/*
 * PathfindingRules.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsProtectedMobility.h"
#include "../gameState/CGameState.h"
#include "PathfindingRules.h"

#include "CGPathNode.h"
#include "CPathfinder.h"
#include "INodeStorage.h"
#include "PathfinderOptions.h"
#include "TurnInfo.h"
#include "NewHorizonsLighthouse.h"

#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapObjects/Quest.h"
#include "../mapping/TerrainTile.h"
#include "../spells/NewHorizonsMagic.h"

void MovementPreparationRule::process(
	const PathNodeInfo & source,
	CDestinationNodeInfo & destination,
	const PathfinderConfig * pathfinderConfig,
	CPathfinderHelper * pathfinderHelper) const
{
	pathfinderHelper->updateTurnInfo(destination.turn);
	const int currentLimit = pathfinderHelper->getMaxMovePoints(source.node->layer,
		source.node->lighthouseDepartureTurn == destination.turn);
	if(currentLimit <= 0 || destination.turn > pathfinderConfig->options.turnLimit)
	{
		destination.blocked = true;
		return;
	}

	const int stepCost = pathfinderHelper->getMovementCost(source, destination, destination.movementLeft);
	destination.step = {stepCost, destination.turn, destination.movementLeft};
	if(destination.movementLeft < stepCost)
	{
		if(!pathfinderHelper->passOneTurnLimitCheck(source)
			|| destination.turn >= pathfinderConfig->options.turnLimit)
		{
			destination.blocked = true;
			return;
		}

		destination.cost += static_cast<float>(destination.movementLeft) / currentLimit;
		++destination.turn;
		pathfinderHelper->updateTurnInfo(destination.turn);
		destination.movementLeft = pathfinderHelper->getMaxMovePoints(source.node->layer);
		if(destination.movementLeft <= 0)
		{
			destination.blocked = true;
			return;
		}
	}

	pathfinderConfig->nodeStorage->prepareDestination(destination, source);
	if(destination.node->locked)
		destination.blocked = true;
}

void MovementCostRule::process(
	const PathNodeInfo & source,
	CDestinationNodeInfo & destination,
	const PathfinderConfig * pathfinderConfig,
	CPathfinderHelper * pathfinderHelper) const
{
	const float currentCost = destination.cost;
	const int currentTurnsUsed = destination.turn;
	const int currentMovePointsLeft = destination.movementLeft;
	const bool sourceDeparture = source.node->lighthouseDepartureTurn == destination.turn;
	const bool newDeparture = destination.action == EPathNodeAction::EMBARK
		&& destination.node->layer == EPathfindingLayer::SAIL
		&& newHorizonsLighthouse::departureTown(*pathfinderHelper->hero, destination.coord, false);
	destination.lighthouseDeparture = sourceDeparture || newDeparture;
	const int sourceLayerMaxMovePoints = pathfinderHelper->getMaxMovePoints(source.node->layer, sourceDeparture);

	const bool priced = destination.step.turn == currentTurnsUsed && destination.step.movement == currentMovePointsLeft;
	const int moveCostPoints = priced ? destination.step.cost
		: pathfinderHelper->getMovementCost(source, destination, currentMovePointsLeft);
	float destinationCost = currentCost;
	int destTurnsUsed = currentTurnsUsed;
	int destMovePointsLeft = currentMovePointsLeft;

	if(currentMovePointsLeft < moveCostPoints)
	{
		// Preparation has already selected the day. Do not silently advance it
		// after the layer/cast rules have validated a different day's abilities.
		destination.blocked = true;
		return;
	}

	if(destination.action == EPathNodeAction::EMBARK || destination.action == EPathNodeAction::DISEMBARK)
	{
		// FREE_SHIP_BOARDING bonus only remove additional penalty
		// land <-> sail transition still cost movement points as normal movement

		const int movementPointsAfterEmbark = newDeparture
			? newHorizonsLighthouse::movementAfterDeparture(destMovePointsLeft, moveCostPoints, *pathfinderHelper->getTurnInfo())
			: pathfinderHelper->movementPointsAfterEmbark(destMovePointsLeft, moveCostPoints,
				destination.action == EPathNodeAction::DISEMBARK, sourceDeparture);

		const int destinationLayerMaxMovePoints = pathfinderHelper->getMaxMovePoints(destination.node->layer,
			destination.lighthouseDeparture);
		const float costBeforeConversion = static_cast<float>(destMovePointsLeft) / sourceLayerMaxMovePoints;
		const float costAfterConversion = static_cast<float>(movementPointsAfterEmbark) / destinationLayerMaxMovePoints;
		const float costDelta = costBeforeConversion - costAfterConversion;

		assert(costDelta >= 0);
		destMovePointsLeft = movementPointsAfterEmbark;
		destinationCost += costDelta;
	}
	else
	{
		// Standard movement
		assert(destMovePointsLeft >= moveCostPoints);
		destMovePointsLeft -= moveCostPoints;
		destinationCost += static_cast<float>(moveCostPoints) / sourceLayerMaxMovePoints;
	}

	// This is shared by ordinary pathing and Nullkiller's movement cost rule.
	// The reserve search itself has no spell/battle/teleport/day-rollover edges.
	if(!pathfinderHelper->canFinishTravelToday(destination.coord, destMovePointsLeft, destination.node->layer))
	{
		destination.blocked = true;
		return;
	}

	// pathfinder / priority queue does not supports negative costs
	assert(destinationCost >= currentCost);

	destination.cost = destinationCost;
	destination.turn = destTurnsUsed;
	destination.movementLeft = destMovePointsLeft;
	if(newDeparture)
	{
		// Select the prospective daily-state bucket before the better-route
		// comparison, not after discarding a route against a different state.
		pathfinderConfig->nodeStorage->prepareDestination(destination, source);
		if(destination.blocked || destination.node->locked)
		{
			destination.blocked = true;
			return;
		}
	}

	if(destination.isBetterWay() &&
		((source.node->turns == destTurnsUsed
			&& (destMovePointsLeft || pathfinderHelper->passOneTurnLimitCheck(destination)))
			|| pathfinderHelper->passOneTurnLimitCheck(source)))
	{
		pathfinderConfig->nodeStorage->commit(destination, source);

		return;
	}

	destination.blocked = true;
}

void PathfinderBlockingRule::process(
	const PathNodeInfo & source,
	CDestinationNodeInfo & destination,
	const PathfinderConfig * pathfinderConfig,
	CPathfinderHelper * pathfinderHelper) const
{
	auto blockingReason = getBlockingReason(source, destination, pathfinderConfig, pathfinderHelper);

	destination.blocked = blockingReason != BlockingReason::NONE;
}

void DestinationActionRule::process(
	const PathNodeInfo & source,
	CDestinationNodeInfo & destination,
	const PathfinderConfig * pathfinderConfig,
	CPathfinderHelper * pathfinderHelper) const
{
	if(destination.action != EPathNodeAction::UNKNOWN)
	{
#ifdef VCMI_TRACE_PATHFINDER
		logAi->trace("Accepted precalculated action at %s", destination.coord.toString());
#endif
		return;
	}

	EPathNodeAction action = EPathNodeAction::NORMAL;
	const auto * hero = pathfinderHelper->hero;

	switch(destination.node->layer.toEnum())
	{
	case EPathfindingLayer::LAND:
		if((source.node->layer == EPathfindingLayer::SAIL || source.node->layer == EPathfindingLayer::AVIATE))
		{
			// TODO: Handle dismebark into guarded areaa
			action = EPathNodeAction::DISEMBARK;
			break;
		}
		/// don't break - next case shared for both land and sail layers
		[[fallthrough]];

	case EPathfindingLayer::SAIL:
		if(destination.isNodeObjectVisitable())
		{
			auto objRel = destination.objectRelations;

			if(destination.nodeObject->ID == Obj::BOAT)
				//FIXME: test boat->layer == EPathfindingLayer::SAIL
				action = EPathNodeAction::EMBARK;
			else if(destination.nodeHero)
			{
				if(destination.heroRelations == PlayerRelations::ENEMIES)
					action = EPathNodeAction::BATTLE;
				else
					action = EPathNodeAction::BLOCKING_VISIT;
			}
			else if(destination.nodeObject->ID == Obj::TOWN)
			{
				if(destination.nodeObject->passableFor(hero))
					action = EPathNodeAction::VISIT;
				else if(objRel == PlayerRelations::ENEMIES)
					action = EPathNodeAction::BATTLE;
			}
			else if(destination.nodeObject->ID == Obj::GARRISON || destination.nodeObject->ID == Obj::GARRISON2)
			{
				if(destination.nodeObject->passableFor(hero))
				{
					if(destination.guarded)
						action = EPathNodeAction::BATTLE;
				}
				else if(objRel == PlayerRelations::ENEMIES)
					action = EPathNodeAction::BATTLE;
			}
			// quest gate: a passable doorway (quest guards are blocked-visitable, handled below)
			else if(const auto * source = destination.nodeObject->asQuestSource();
				source && source->requiresQuestToPass() && !destination.nodeObject->isBlockedVisitable())
			{
				const auto * quest = source->getActiveQuest();
				// first encounter: stop so the player learns of the gate before passing through
				if(quest && !quest->isKnownTo(hero->getOwner()))
					action = EPathNodeAction::BLOCKING_VISIT;
				else if(destination.nodeObject->passableFor(hero))
				{
					if(destination.guarded)
						action = EPathNodeAction::BATTLE;
				}
				else
					action = EPathNodeAction::BLOCKING_VISIT;
			}
			else if(destination.isGuardianTile)
				action = EPathNodeAction::BATTLE;
			else if(destination.nodeObject->isBlockedVisitable() && !(pathfinderConfig->options.useCastleGate && destination.nodeObject->ID == Obj::TOWN))
				action = EPathNodeAction::BLOCKING_VISIT;

			if(action == EPathNodeAction::NORMAL)
			{
				if(destination.guarded)
					action = EPathNodeAction::BATTLE;
				else
					action = EPathNodeAction::VISIT;
			}
		}
		else if(destination.guarded)
			action = EPathNodeAction::BATTLE;

		break;

	case EPathfindingLayer::AVIATE:
		//for simplicity, do not consider airship embarking as part of path planning
		break;
	}


	destination.action = action;
}

void MovementAfterDestinationRule::process(
	const PathNodeInfo & source,
	CDestinationNodeInfo & destination,
	const PathfinderConfig * config,
	CPathfinderHelper * pathfinderHelper) const
{
	auto blocker = getBlockingReason(source, destination, config, pathfinderHelper);

	if(blocker == BlockingReason::DESTINATION_GUARDED && destination.action == EPathNodeAction::BATTLE)
	{
		return; // allow bypass guarded tile but only in direction of guard, a bit UI related thing
	}

	destination.blocked = blocker != BlockingReason::NONE;
}


PathfinderBlockingRule::BlockingReason MovementAfterDestinationRule::getBlockingReason(
	const PathNodeInfo & source,
	const CDestinationNodeInfo & destination,
	const PathfinderConfig * config,
	const CPathfinderHelper * pathfinderHelper) const
{
	switch(destination.action)
	{
	/// TODO: Investigate what kind of limitation is possible to apply on movement from visitable tiles
	/// Likely in many cases we don't need to add visitable tile to queue when hero doesn't fly
	case EPathNodeAction::VISIT:
	{
		/// For now we only add visitable tile into queue when it's teleporter that allow transit
		/// Movement from visitable tile when hero is standing on it is possible into any layer
		const auto * objTeleport = dynamic_cast<const CGTeleport *>(destination.nodeObject);
		if(pathfinderHelper->isAllowedTeleportEntrance(objTeleport))
		{
			/// For now we'll always allow transit over teleporters
			/// Transit over whirlpools only allowed when hero is protected
			return BlockingReason::NONE;
		}
		else if(destination.nodeObject->ID == Obj::GARRISON
			|| destination.nodeObject->ID == Obj::GARRISON2)
		{
			/// Transit via unguarded garrisons is always possible
			return BlockingReason::NONE;
		}
		else if(const auto * source = destination.nodeObject->asQuestSource();
			source && source->requiresQuestToPass() && !destination.nodeObject->isBlockedVisitable())
		{
			// Transit through an opened non-toll gate. A toll gate must be a conscious stop:
			// the hero lands on it (paying) instead of being routed through for free.
			const auto * quest = source->getActiveQuest();
			if(quest && quest->isToll())
				return BlockingReason::DESTINATION_VISIT;

			return BlockingReason::NONE;
		}

		return BlockingReason::DESTINATION_VISIT;
	}

	case EPathNodeAction::BLOCKING_VISIT:
		return BlockingReason::DESTINATION_BLOCKVIS;

	case EPathNodeAction::NORMAL:
		return BlockingReason::NONE;

	case EPathNodeAction::EMBARK:
		if(pathfinderHelper->options.useEmbarkAndDisembark)
			return BlockingReason::NONE;

		return BlockingReason::DESTINATION_BLOCKED;

	case EPathNodeAction::DISEMBARK:
		if(pathfinderHelper->options.useEmbarkAndDisembark)
			return destination.guarded ? BlockingReason::DESTINATION_GUARDED : BlockingReason::NONE;

		return BlockingReason::DESTINATION_BLOCKED;

	case EPathNodeAction::BATTLE:
		// H3 rule: do not allow direct attack on wandering monsters if hero lands on visitable object
		if (config->options.originalFlyRules && destination.nodeObject && source.node->layer == EPathfindingLayer::AIR)
			return BlockingReason::DESTINATION_BLOCKED;

		// Movement after BATTLE action only possible from guarded tile to guardian tile
		if(destination.guarded)
		{
			if (pathfinderHelper->options.ignoreGuards)
				return BlockingReason::NONE;
			else
				return BlockingReason::DESTINATION_GUARDED;
		}
		break;
	}

	return BlockingReason::DESTINATION_BLOCKED;
}


PathfinderBlockingRule::BlockingReason MovementToDestinationRule::getBlockingReason(
	const PathNodeInfo & source,
	const CDestinationNodeInfo & destination,
	const PathfinderConfig * pathfinderConfig,
	const CPathfinderHelper * pathfinderHelper) const
{

	if(destination.node->accessible == EPathAccessibility::BLOCKED)
		return BlockingReason::DESTINATION_BLOCKED;
	if(pathfinderHelper->hero && !pathfinderHelper->hero->inBoat() && pathfinderHelper->protectedMobilityEnabled()
		&& (source.node->layer == EPathfindingLayer::AIR || destination.node->layer == EPathfindingLayer::AIR)
		&& !newHorizonsProtectedMobility::segmentClear(true, pathfinderHelper->hero->cb->gameState().getMap(), source.coord, destination.coord))
		return BlockingReason::DESTINATION_BLOCKED;

	switch(destination.node->layer.toEnum())
	{
	case EPathfindingLayer::LAND:
		if(!pathfinderHelper->canMoveBetween(source.coord, destination.coord))
			return BlockingReason::DESTINATION_BLOCKED;

		if(source.guarded)
		{
			if(source.node->layer != EPathfindingLayer::AIR // zone of control is ignored when flying
				&& !pathfinderConfig->options.ignoreGuards
				&&	(!destination.isGuardianTile || pathfinderHelper->getGuardiansCount(source.coord) > 1)) // Can step into tile of guard
			{
				return BlockingReason::SOURCE_GUARDED;
			}
		}

		break;

	case EPathfindingLayer::SAIL:
		if(!pathfinderHelper->canMoveBetween(source.coord, destination.coord))
			return BlockingReason::DESTINATION_BLOCKED;

		if(source.guarded)
		{
			// Hero embarked a boat standing on a guarded tile -> we must allow to move away from that tile
			if(source.node->action != EPathNodeAction::EMBARK && !destination.isGuardianTile)
				return BlockingReason::SOURCE_GUARDED;
		}

		if(source.node->layer == EPathfindingLayer::LAND)
		{
			if(!destination.isNodeObjectVisitable())
				return BlockingReason::DESTINATION_BLOCKED;

			if(!destination.nodeHero && !destination.nodeObject->isCoastVisitable())
				return BlockingReason::DESTINATION_BLOCKED;
		}
		else if(destination.isNodeObjectVisitable() && destination.nodeObject->ID == Obj::BOAT)
		{
			/// Hero in boat can't visit empty boats
			return BlockingReason::DESTINATION_BLOCKED;
		}

		break;

	case EPathfindingLayer::WATER:
		if(!pathfinderHelper->canMoveBetween(source.coord, destination.coord))
			return BlockingReason::DESTINATION_BLOCKED;

		if (destination.node->accessible != EPathAccessibility::ACCESSIBLE)
			return BlockingReason::DESTINATION_BLOCKED;

		if(destination.guarded)
			return BlockingReason::DESTINATION_BLOCKED;

		break;
	}

	return BlockingReason::NONE;
}

void LayerTransitionRule::process(
	const PathNodeInfo & source,
	CDestinationNodeInfo & destination,
	const PathfinderConfig * pathfinderConfig,
	CPathfinderHelper * pathfinderHelper) const
{
	if((destination.node->layer == EPathfindingLayer::AIR || destination.node->layer == EPathfindingLayer::WATER)
		&& !pathfinderHelper->getTurnInfo()->isLayerAvailable(destination.node->layer))
	{
		destination.blocked = true;
		return;
	}

	if(source.node->layer == destination.node->layer)
		return;

	const auto * hero = pathfinderHelper->hero;

	switch(source.node->layer.toEnum())
	{
	case EPathfindingLayer::LAND:
		if(destination.node->layer == EPathfindingLayer::SAIL || destination.node->layer == EPathfindingLayer::AVIATE)
		{
			/// Cannot enter empty water tile from land -> it has to be visitable
			if(destination.node->accessible == EPathAccessibility::ACCESSIBLE)
				destination.blocked = true;
		}

		break;

	case EPathfindingLayer::SAIL:
		// have to disembark first before visiting objects on land
		if (destination.tile->visitable())
			destination.blocked = true;

		//can disembark only on accessible tiles or tiles guarded by nearby monster
		if((destination.node->accessible != EPathAccessibility::ACCESSIBLE && destination.node->accessible != EPathAccessibility::GUARDED))
			destination.blocked = true;

		//cannot disembark on a hole (e.g. after digging for Grail) - hole is neither visitable nor blocking, so check for it explicitly
		if(pathfinderHelper->isTileBlockedByHole(destination.coord))
			destination.blocked = true;

		break;

	case EPathfindingLayer::AVIATE:
		if(destination.node->layer == EPathfindingLayer::LAND)
		{
			//disembark before visiting objects on land
			if(destination.tile->visitable())
				destination.blocked = true;
			//can disembark only on accessible tiles or tiles guarded by nearby monster
			if((destination.node->accessible != EPathAccessibility::ACCESSIBLE && destination.node->accessible != EPathAccessibility::GUARDED))
				destination.blocked = true;
		}
		else if(destination.node->layer == EPathfindingLayer::AIR)
		{
			if(destination.node->accessible != EPathAccessibility::FLYABLE)
				destination.blocked = true;
		}

		break;

	case EPathfindingLayer::AIR:
		if(destination.node->layer == EPathfindingLayer::AVIATE)
		{
			if(destination.node->accessible != EPathAccessibility::ACCESSIBLE)
				destination.blocked = true;

			// cannot aviate if not in an airship (e.g. when flying with spell or artifact)
			if (!hero->inBoat() || hero->getBoat()->layer != EPathfindingLayer::AVIATE)
				destination.blocked = true;
			break;
		}
		if(destination.node->layer == EPathfindingLayer::LAND && hero->inBoat())
		{
			// while flying in airship (not hovering) can only switch to AVIATE, not immediately LAND
			destination.blocked = true;
			break;
		}
		if(pathfinderConfig->options.originalFlyRules)
		{
			if(source.node->accessible != EPathAccessibility::ACCESSIBLE && source.node->accessible != EPathAccessibility::VISITABLE)
			{
				if (destination.node->accessible == EPathAccessibility::BLOCKVIS)
				{
					// Can't visit 'blockvisit' objects on coast if hero will end up on water terrain
					if (source.tile->blocked() || !destination.tile->entrableTerrain(source.tile))
						destination.blocked = true;
				}
			}
		}
		else
		{
			// Hero that fly can only land on accessible tiles
			if(destination.node->accessible != EPathAccessibility::ACCESSIBLE && destination.nodeObject)
				destination.blocked = true;
		}

		break;

	case EPathfindingLayer::WATER:
		if(destination.node->accessible != EPathAccessibility::ACCESSIBLE && destination.node->accessible != EPathAccessibility::VISITABLE)
		{
			/// Hero that walking on water can transit to accessible and visitable tiles
			/// Though hero can't interact with blocking visit objects while standing on water
			destination.blocked = true;
		}

		break;
	}
}
