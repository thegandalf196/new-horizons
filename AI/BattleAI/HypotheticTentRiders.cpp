/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HypotheticTentRiders.h"
#include "HypotheticBattle.h"
#include "StackWithBonuses.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/HealingReceipt.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"

void tentRidersAI::begin(StackWithBonuses & unit, BattleUnitTurnReason reason)
{
	const bool normal = reason == BattleUnitTurnReason::TURN_QUEUE
		|| reason == BattleUnitTurnReason::AUTOMATIC_ACTION;
	if(normal)
		unit.tentRiders.beginNormal(unit.waiting);
	else
		unit.tentRiders.beginExtra();
}

bool tentRidersAI::tonicStrike(const HypotheticBattle & battle, const BattleAttackInfo & hit)
{
	if(!hit.attacker || !hit.defender || hit.shooting || hit.secondaryAttack || hit.retaliation
		|| hit.bracePreemptive || hit.preemptiveDamagePercent != 0 || hit.cleaveDamagePercent != 0)
		return false;
	const auto * actor = battle.battleGetUnitByID(hit.attacker->unitId());
	return actor && newHorizonsEquipment::tentRiders(*actor).tonicArmed;
}

void tentRidersAI::resolveTonic(HypotheticBattle & battle, uint32_t attacker, int64_t removedHP)
{
	auto actor = battle.getForUpdate(attacker);
	if(!actor || !actor->tentRiders.tonicArmed || removedHP <= 0)
		return;
	auto amount = newHorizonsEquipment::tentTonicRestoration(actor->tentRiders, removedHP);
	actor->tentRiders.clear();
	if(amount > 0 && actor->alive())
		actor->heal(amount, battle::livingPermanentHealingLevel(*actor), EHealPower::PERMANENT);
}
