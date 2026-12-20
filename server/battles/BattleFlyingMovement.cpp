/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "BattleVoluntaryMovementHistory.h"
#include "../../lib/battle/GateDrawbridgeFootprint.h"
#include "../../lib/battle/NewHorizonsLivingInferno.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/CStack.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../CGameHandler.h"
bool BattleActionProcessor::commitFlyingMovement(const CBattleInfoCallback & battle, const CStack & unit,
	const FlightMovementInput & input, newHorizonsLivingInferno::Trail & trail, MovementResult & result)
{
	if(input.distance > input.movementRange || input.path.empty())
		return true;
	const int flightDist = BattleHex::getDistance(input.start, input.destination);
	bool crossesOccupied = false;
	for(const auto * other : battle.battleAliveUnits())
	{
		if(!other || other->unitId() == unit.unitId())
			continue;
		for(const auto hex : other->getHexes())
			if(hex.isAvailable() && hex != input.start && hex != input.destination
				&& BattleHex::getDistance(input.start, hex) + BattleHex::getDistance(hex, input.destination) == flightDist)
			{
				crossesOccupied = true;
				break;
			}
		if(crossesOccupied)
			break;
	}
	std::set<uint32_t> opportunityStruck;
	if(input.provokesOpportunityAttacks
		&& !resolveOpportunityAttacksOnLeave(battle, &unit, input.start, input.destination, opportunityStruck, crossesOccupied))
		return false;
	if(input.canUseGate && input.gateState != EGateState::OPENED
		&& gateDrawbridgeFootprintContains(unit, input.destination, input.hasWideMoat))
	{
		BattleUpdateGateState gate;
		gate.battleID = battle.getBattle()->getBattleID();
		gate.state = EGateState::OPENED;
		gameHandler->sendAndApply(gate);
	}
	BattleStackMoved movement;
	movement.battleID = battle.getBattle()->getBattleID();
	movement.stack = unit.unitId();
	BattleHexArray tiles;
	tiles.insert(input.path[0]);
	movement.tilesToMove = tiles;
	movement.distance = input.distance;
	movement.teleporting = false;
	breakSanctuary(battle, &unit);
	gameHandler->sendAndApply(movement);
	result.destinationCommitted |= unit.getPosition() == input.destination;
	result.voluntaryFlightDistance = input.voluntary && result.destinationCommitted ? input.distance : 0;
	battleVoluntaryMovementHistory::record(*gameHandler, battle, unit, input.voluntary, input.start, unit.getPosition(),
		input.distance);
	trail.traverse(input.start, movement.tilesToMove, true);
	result.distance = input.distance;
	result.movementCost = input.distance;
	if(input.voluntary)
		resolveOverwatch(battle, &unit, input.start, unit.getPosition(), crossesOccupied);
	if(!unit.alive())
		return false;
	const auto state = unit.acquireState();
	return !state || !state->armorerLastStandEndedActivation;
}
