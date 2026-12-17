/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
int64_t engagementPick(const DamageRange & range, Roll roll, bool attackersBlow)
{
	if(roll == Roll::MID)
		return std::midpoint(range.min, range.max);
	return (roll == Roll::HIGH) == attackersBlow ? range.max : range.min;
}

DamageRange engagementSpan(int64_t a, int64_t b)
{
	return {std::min(a, b), std::max(a, b)};
}
}

Outcome walk(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, Roll roll)
{
	Outcome outcome;
	const auto attackerState = attacker.acquireState();
	const auto defenderState = defender.acquireState();
	for(const auto & blow : engagement.blows)
	{
		const bool attackersBlow = blow.actor == engagement.attacker;
		auto & actor = attackersBlow ? *attackerState : *defenderState;
		auto & victim = attackersBlow ? *defenderState : *attackerState;
		if(!actor.alive() || !victim.alive() || (blow.gate == BlowGate::ALSO_RETALIATION_LEFT && !actor.ableToRetaliate()))
			continue;
		BlowOutcome result{blow, battle.calculateDmgRange(blowInfo(blow, actor, victim))};
		const auto countBefore = victim.getCount();
		result.damage = engagementPick(result.range.damage, roll, attackersBlow);
		victim.damage(result.damage);
		result.kills = countBefore - victim.getCount();
		actor.afterAttack(blow.ranged, blow.role != BlowRole::PRIMARY);
		(attackersBlow ? outcome.dealt : outcome.taken) += result.damage;
		(attackersBlow ? outcome.killed : outcome.lost) += result.kills;
		outcome.blows.push_back(std::move(result));
	}
	return outcome;
}

Forecast forecast(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender)
{
	const auto low = walk(battle, engagement, attacker, defender, Roll::LOW);
	const auto high = walk(battle, engagement, attacker, defender, Roll::HIGH);
	Forecast result;
	result.dealt.damage = engagementSpan(low.dealt, high.dealt);
	result.dealt.kills = engagementSpan(low.killed, high.killed);
	result.taken.damage = engagementSpan(low.taken, high.taken);
	result.taken.kills = engagementSpan(low.lost, high.lost);
	return result;
}

DamageEstimation estimateMelee(const CBattleInfoCallback & battle, const BattleAttackInfo & firstBlow,
	DamageEstimation * retaliation)
{
	const auto engagement = meleeEngagement(battle, *firstBlow.attacker, *firstBlow.defender,
		{firstBlow.attackerPos, firstBlow.chargeDistance, firstBlow.voluntaryFlightDistance});
	if(!engagement.supported())
	{
		auto result = battle.battleEstimateDamage(firstBlow, retaliation);
		result.kills.min = std::min<int64_t>(result.kills.min, firstBlow.defender->getCount());
		result.kills.max = std::min<int64_t>(result.kills.max, firstBlow.defender->getCount());
		return result;
	}
	const auto result = forecast(battle, engagement, *firstBlow.attacker, *firstBlow.defender);
	if(retaliation)
		*retaliation = result.taken;
	return result.dealt;
}
}

VCMI_LIB_NAMESPACE_END
