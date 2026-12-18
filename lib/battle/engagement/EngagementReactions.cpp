/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementReactions.h"
#include "Engagement.h"
#include "EngagementCache.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../NewHorizonsBattlecraft.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsCombatSkills.h"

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

int bulwarkPreemptive(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender)
{
	if(!defender.defended() || !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&defender)
		|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker))
		return 0;
	const auto * state = dynamic_cast<const CUnitState *>(&defender);
	if(state ? state->bulwarkPreemptiveUsed : defender.acquireState()->bulwarkPreemptiveUsed)
		return 0;
	const auto * hero = battle.battleGetOwnerHero(&defender);
	return newHorizonsBulwark::preemptivePercent(newHorizonsBulwark::rank(hero), newHorizonsBulwark::hasBogAmbush(hero));
}

int bulwarkReflection(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged)
{
	if(!defender.defended() || !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&defender)
		|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker))
		return 0;
	const auto * hero = battle.battleGetOwnerHero(&defender);
	return newHorizonsBulwark::reflectionBasisPoints(newHorizonsBulwark::rank(hero), ranged,
		newHorizonsBulwark::hasThickHide(hero), newHorizonsBulwark::hasVengefulMire(hero));
}

std::vector<Blow> preempts(const CBattleInfoCallback & battle, const Unit & actor, const Unit & victim, const Blow & provoking)
{
	std::vector<Blow> result;
	if(provoking.ranged || provoking.role == BlowRole::PREEMPTIVE)
		return result;
	// An answer provokes only Battlecraft's strike; the actor's own blow also Brace's and Bulwark's.
	const bool own = provoking.role == BlowRole::PRIMARY;
	const auto strike = [&](Preempt kind, int percent)
	{
		result.push_back({.actor = victim.unitId(), .victim = actor.unitId(), .role = BlowRole::PREEMPTIVE,
			.actorPos = provoking.victimPos, .victimPos = provoking.actorPos, .preempt = kind, .preemptivePercent = percent});
	};
	if(const int percent = battlecraftPreemptive(battle, actor, victim); percent > 0)
		strike(Preempt::BATTLECRAFT, percent);
	const auto bf = cache::battle(battle);
	if(own && (bf.hasBrace[0] || bf.hasBrace[1]) && battle.battleCanTriggerHeroOrderBrace(&actor, &victim, provoking.travel, false, false))
		strike(Preempt::BRACE, 0);
	if(const int percent = own ? bulwarkPreemptive(battle, actor, victim) : 0; percent > 0)
		strike(Preempt::BULWARK, percent);
	return result;
}
}

VCMI_LIB_NAMESPACE_END
