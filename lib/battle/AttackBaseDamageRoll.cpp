/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AttackBaseDamageRoll.h"
#include "BattleAttackInfo.h"
#include "CBattleInfoCallback.h"
#include "DamagePayloadPreparation.h"
#include "DamageInteger.h"
#include "IBattleState.h"
#include "Unit.h"
#include "../combatScripts/NativeDamageFacts.h"
#include "../combatScripts/NativeDamageFactors.h"
#include <cmath>
#include <stdexcept>

DamageRange CBattleInfoCallback::battleAttackBaseDamageRange(const BattleAttackInfo & info) const
{
	if(!getBattle() || !info.attacker || !info.defender || info.attacker->getCount() <= 0
		|| info.sampledBaseDamage != -1)
		throw std::invalid_argument("Attack base range requires an unsampled live attacker and target");
	DamagePayloadPreparation preparation;
	prepareAttackDamageContext(info, preparation);
	preparePhysicalDamageModifiers(info, preparation);
	prepareDamageOrders(info, preparation);
	finalizeDamagePayload(info, preparation.payload, preparation.currentBattle);
	// Equipment is deterministic output added after the ordinary base roll.
	preparation.payload.machineEquipmentDamage = 0.0;
	const auto facts = nativeDamage::capture(*this, preparation.payload);
	const auto [low, high] = nativeDamage::baseDamage(preparation.payload, facts);
	return {damageInteger::boundedNonnegative(std::floor(low)),
		damageInteger::boundedNonnegative(std::floor(high))};
}

AttackBaseDamageRoll sampleAttackBaseDamageRoll(const CBattleInfoCallback & battle,
	const BattleAttackInfo & info, vstd::RNG & rng)
{
	if(!battle.getBattle() || !info.attacker || !info.defender || info.attacker->getCount() <= 0
		|| info.sampledBaseDamage != -1)
		throw std::invalid_argument("Attack sampling requires one unsampled live attacker and target");
	const auto range = battle.battleAttackBaseDamageRange(info);
	const auto count = info.attacker->getCount();
	const auto damage = battle.getBattle()->getActualDamage(range, count, rng);
	return {info.attacker->unitId(), count, range, damage};
}

bool bindAttackBaseDamageRoll(const AttackBaseDamageRoll & roll, BattleAttackInfo & info)
{
	if(!info.attacker || info.attacker->unitId() != roll.attackerId || roll.attackerCount <= 0
		|| info.attacker->getCount() != roll.attackerCount || roll.range.min < 0
		|| roll.range.max < roll.range.min || roll.damage < roll.range.min || roll.damage > roll.range.max
		|| (info.sampledBaseDamage != -1 && info.sampledBaseDamage != roll.damage))
		return false;
	info.sampledBaseDamage = roll.damage;
	return true;
}
