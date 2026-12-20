/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "ConsecratedArms.h"
#include "UnitShieldState.h"
#include <map>
struct BattleAttackInfo;
struct DamageEstimation;
namespace consecratedArms
{
struct JudgmentPotency
{
	int basisPoints = 0;
	bool righteousSentence = false;
};
DLL_LINKAGE int fearlessAdvanceChance(const battle::Unit & attacker);
/// Dauntless Assault: how much weaker a melee retaliation against the praying
/// stack is, in basis points; 0 for any other attack.
DLL_LINKAGE int retaliationReductionBasisPoints(const BattleAttackInfo & attack);
/// Applies that reduction after the calculator. Does nothing to an estimate that
/// met a Resistance (resistanceUsedBasisPoints), where Dauntless Assault is one
/// of the sources of the single weakened-retaliation modifier.
DLL_LINKAGE void adjustRetaliationDamage(const BattleAttackInfo & attack, DamageEstimation & damage);
DLL_LINKAGE int64_t judgmentDamage(int64_t actualBodyDamage, int judgmentBP, bool righteousSentence, bool targetAlreadyActed);
DLL_LINKAGE JudgmentPotency judgmentPotency(const battle::Unit & source);
DLL_LINKAGE int64_t judgmentRawDamage(const JudgmentPotency & potency, const battle::Unit & target, int64_t actualBodyDamage);
DLL_LINKAGE int64_t casualtyLimit(int64_t currentCount, int casualtyCeilingBP);
/// The damage context of one creature blow on `target`. `vow` holds the blow's Unbroken Vow
/// casualty quotas, one for each unit it strikes, captured when the blow first strikes it.
DLL_LINKAGE battle::DamageContext strikeDamageContext(std::map<uint32_t, battle::VowCasualtyQuota> & vow,
	const battle::Unit & target, battle::DamageClass strikeClass);
}
