/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HypotheticTentRiders.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/CUnitState.h"

void tentRidersAI::begin(battle::CUnitState & unit, BattleUnitTurnReason reason)
{
	const bool normal = reason == BattleUnitTurnReason::TURN_QUEUE
		|| reason == BattleUnitTurnReason::AUTOMATIC_ACTION;
	if(!normal)
	{
		unit.tentRiders.beginExtra();
		return;
	}
	const bool resumed = unit.waiting;
	auto budget = unit.tentRiders.beginNormal(resumed);
	if(budget > 0 && unit.alive())
		unit.heal(budget, EHealLevel::HEAL, EHealPower::PERMANENT);
	if(!resumed)
		unit.removeUnitBonus(CSelector(newHorizonsEquipment::isTentRiderBonus));
}
