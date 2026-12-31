/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"

#include "../NewHorizonsArchery.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
void enchant(Engagement & engagement, int percent)
{
	for(auto & blow : engagement.blows)
		if(blow.actor == engagement.attacker && blow.role == BlowRole::PRIMARY)
			blow.enchantedPercent = percent;
}

BattleAttackInfo blowInfo(const Blow & blow, const Unit & actor, const Unit & victim)
{
	// A counter-path blow never charges; only the mover's own blow carries its travel.
	const bool answer = blow.role != BlowRole::PRIMARY;
	// Stand Ready's strike is no retaliation; Battlecraft's pre-emptive strike travels as one.
	const bool brace = blow.preempt == Preempt::BRACE;
	const bool retaliation = answer && !brace;
	BattleAttackInfo info(&actor, &victim, answer ? 0 : blow.travel, blow.ranged);
	info.attackerPos = blow.actorPos;
	info.defenderPos = blow.victimPos;
	info.secondaryAttack = blow.secondary;
	info.ordinaryAttackIndex = blow.index;
	info.retaliation = retaliation;
	info.voluntaryTravelDistance = answer || blow.secondary ? 0 : blow.travel;
	info.voluntaryFlightDistance = answer || blow.secondary ? 0 : blow.voluntaryFlight;
	info.defenderVoluntaryTravelDistance = retaliation && !blow.secondary ? blow.travel : 0;
	info.bracePreemptive = brace;
	info.preemptiveDamagePercent = blow.preemptivePercent;
	info.cleaveDamagePercent = blow.cleavePercent;
	info.enchantedDamagePercent = answer ? 0 : blow.enchantedPercent;
	info.archeryRangedDamageMultiplierPercent = blow.role == BlowRole::COUNTERFIRE
		? newHorizonsArchery::COUNTERFIRE_DAMAGE_PERCENT : blow.damagePercent;
	return info;
}
}

VCMI_LIB_NAMESPACE_END
