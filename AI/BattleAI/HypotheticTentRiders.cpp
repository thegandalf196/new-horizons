/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HypotheticBattle.h"
#include "StackWithBonuses.h"
#include "../../lib/battle/BodyHealthLoss.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include <limits>
#include "HypotheticTentRiders.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/CUnitState.h"

void tentRidersAI::begin(StackWithBonuses & unit, BattleUnitTurnReason reason)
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

std::optional<tentRidersAI::PreparedPain> tentRidersAI::preparePain(const CBattleInfoCallback & battle,
	const BattleAttackInfo & attack, const battle::CUnitState & target)
{
	if(!attack.attacker || !attack.defender || attack.shooting || attack.secondaryAttack
		|| attack.bracePreemptive || attack.preemptiveDamagePercent > 0 || attack.cleaveDamagePercent > 0
		|| target.tentRiders.painReturnBasisPoints <= 0)
		return std::nullopt;
	auto profile = newHorizonsEquipment::captureTentFireShield(target);
	if(!battle.isMeleeAttackPossible(attack.attacker, attack.defender))
		profile.ordinaryBasisPoints = 0;
	const auto range = battle.calculateDmgRange(attack);
	return PreparedPain{attack.attacker->unitId(), profile, target.getAvailableHealth(),
		target.getHealth().getTemporaryHitPoints(), range.damage.max, range.damageBeforeDefense.max};
}
std::optional<tentRidersAI::Reflection> tentRidersAI::completePain(const PreparedPain & before,
	battle::CUnitState & target, int64_t appliedDamage)
{
	const auto lost = battle::bodyHealthLoss(appliedDamage, before.temporary);
	if(lost <= 0)
		return std::nullopt;
	target.tentRiders.painReturnBasisPoints = 0;
	auto * projected = dynamic_cast<StackWithBonuses *>(&target);
	if(!projected)
		throw std::logic_error("Tent reflection requires a writable forecast unit");
	projected->removeUnitBonus(CSelector([](const Bonus * bonus)
	{
		return newHorizonsEquipment::isTentRiderBonus(bonus) && bonus->stacking == "fireShield";
	}));
	const auto scaled = before.damageMaximum > 0
		? static_cast<long double>(appliedDamage) * before.beforeDefenseMaximum / before.damageMaximum : 0;
	const auto preDefense = static_cast<int64_t>(std::min<long double>(
		std::numeric_limits<int64_t>::max(), std::max(0.0L, scaled)));
	return Reflection{before.attacker, newHorizonsEquipment::tentFireShieldReturnDamage(
		before.profile, lost, preDefense, before.health, true)};
}
std::optional<uint32_t> tentRidersAI::reflect(HypotheticBattle & battle, const Reflection & reflection)
{
	auto actor = battle.getForUpdate(reflection.attacker);
	if(!actor || !actor->alive() || reflection.raw <= 0)
		return std::nullopt;
	auto damage = newHorizonsMagicalAbilityDamage::adjustFireDamage(battle, *actor, reflection.raw);
	actor->damageWithContext(damage, false, battle::DamageProvenance::MAGICAL_CREATURE,
		{battle::DamageClass::MAGICAL, battle::DamageOrigin::CREATURE_ABILITY});
	return actor->alive() ? std::nullopt : std::optional<uint32_t>(actor->unitId());
}
