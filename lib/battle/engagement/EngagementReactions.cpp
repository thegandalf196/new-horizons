/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementReactions.h"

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
}

VCMI_LIB_NAMESPACE_END
