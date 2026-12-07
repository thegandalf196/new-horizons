/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "BattleVoluntaryMovementHistory.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsSecretTunnel.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"

BattleActionProcessor::MovementResult BattleActionProcessor::moveToAttackSource(const CBattleInfoCallback & battle,
	const CStack & stack, BattleHex dest, const CStack * target)
{
	const auto distance = newHorizonsSecretTunnel::sortieDistance(battle, stack, dest);
	if(!distance)
		return moveStack(battle, stack.unitId(), dest, voluntaryMovementAction);

	// Validate the whole sortie before the stack leaves: it must strike from there.
	auto projected = stack.acquireState();
	projected->setPosition(dest);
	if(!target || !battle.isMeleeAttackPossible(projected.get(), target))
	{
		gameHandler->complain("A Secret Tunnel sortie must strike from a legal melee hex.");
		return {0, 0, false, true};
	}

	const auto start = stack.getPosition();
	MovementResult result;
	if(!tunnelStack(battle, stack, dest, *distance))
		return {0, 0, false, true};
	result.distance = *distance;
	result.movementCost = *distance;
	result.destinationCommitted = true;
	battleVoluntaryMovementHistory::record(*gameHandler, battle, stack, voluntaryMovementAction, start, dest, *distance);

	// The stack emerges onto its attack hex: resolve what lies there, as on landing.
	auto passed = stack.getHexes(start);
	if(stack.alive() && battle.handleObstacleTriggersForUnit(*gameHandler->spellEnv, stack, passed))
		return result;
	// A stack stopped at the exit goes back through the tunnel rather than staying outside.
	result.obstacleHit = true;
	if(stack.alive())
		tunnelStack(battle, stack, start, *distance);
	return result;
}

bool BattleActionProcessor::tunnelStack(const CBattleInfoCallback & battle, const CStack & stack, BattleHex dest, int distance)
{
	BattleHex endpoint = dest;
	const auto accessibility = battle.getAccessibility(&stack);
	if(!accessibility.accessible(endpoint, &stack))
	{
		// Something now holds the starting hex: surface at the nearest free hex inside the walls.
		const auto nearest = accessibility.nearestLegalPosition(dest, stack.doubleWide(), stack.unitSide());
		if(!nearest || !newHorizonsSecretTunnel::insideWalls(stack, *nearest))
		{
			logGlobal->warn("Secret Tunnel: %s has no free exit near hex %d", stack.nodeName(), dest.toInt());
			return false;
		}
		endpoint = *nearest;
	}

	BattleStackMoved movement;
	movement.battleID = battle.getBattle()->getBattleID();
	movement.stack = stack.unitId();
	movement.tilesToMove.insert(endpoint);
	movement.distance = distance;
	movement.teleporting = true;
	gameHandler->sendAndApply(movement);
	return stack.getPosition() == endpoint;
}

BattleActionProcessor::MeleeReturnResult BattleActionProcessor::returnThroughSecretTunnel(const CBattleInfoCallback & battle,
	const CStack & stack, BattleHex home)
{
	MeleeReturnResult result;
	if(!stack.alive())
		return result;
	const auto from = stack.getPosition();
	const int distance = BattleHex::getDistance(from, home);
	if(!tunnelStack(battle, stack, home, distance))
		return result;
	result.movementCost = distance;
	auto passed = stack.getHexes(from);
	battle.handleObstacleTriggersForUnit(*gameHandler->spellEnv, stack, passed);
	return result;
}
