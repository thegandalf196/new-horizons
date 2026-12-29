/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementReactions.h"
#include "Engagement.h"
#include "EngagementCache.h"

#include "../CBattleInfoCallback.h"
#include "../NewHorizonsBattlecraft.h"
#include "../NewHorizonsCombatSkills.h"
#include "../Unit.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::reactions
{
int battlecraftPreemptive(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender)
{
	if(!newHorizonsCombatSkills::isPhysicalCreatureAttack(&attacker, true) || !battle.battleMatchOwner(&attacker, &defender, false))
		return 0;
	return newHorizonsBattlecraft::preemptiveStrikeDamagePercent(battle.battleGetOwnerHero(&defender), &defender,
		battle.battleGetRound());
}

bool stillStrikes(const Unit & actor, bool answering)
{
	return answering ? actor.ableToRetaliate() : actor.canMove();
}

std::vector<Blow> preempts(const CBattleInfoCallback & battle, const Unit & actor, const Unit & victim, const Blow & provoking)
{
	std::vector<Blow> result;
	if(provoking.ranged || provoking.role == BlowRole::PREEMPTIVE)
		return result;
	// An answer provokes only Battlecraft's strike; the actor's first blow also Stand Ready's.
	const bool own = provoking.role == BlowRole::PRIMARY;
	const auto strike = [&](Preempt kind, int percent)
	{
		result.push_back({.actor = victim.unitId(), .victim = actor.unitId(), .role = BlowRole::PREEMPTIVE,
			.actorPos = provoking.victimPos, .victimPos = provoking.actorPos, .preempt = kind, .preemptivePercent = percent});
	};
	if(const int percent = battlecraftPreemptive(battle, actor, victim); percent > 0)
		strike(Preempt::BATTLECRAFT, percent);
	if(own && provoking.index == 0 && cache::battle(battle).hasStandReady && battle.battleStandReadyStrikesFirst(&actor, &victim))
		strike(Preempt::BRACE, 0);
	return result;
}
}

VCMI_LIB_NAMESPACE_END
