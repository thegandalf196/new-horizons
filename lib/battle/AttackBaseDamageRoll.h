/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "IBattleInfoCallback.h"

class CBattleInfoCallback;
struct BattleAttackInfo;
namespace vstd { class RNG; }

/// Ephemeral receipt for one committed shot's attacker-side base roll. Target
/// defenses are applied independently after binding the same receipt to a hit.
struct AttackBaseDamageRoll
{
	uint32_t attackerId = 0;
	int32_t attackerCount = 0;
	DamageRange range;
	int64_t damage = 0;
};
DLL_LINKAGE AttackBaseDamageRoll sampleAttackBaseDamageRoll(const CBattleInfoCallback &,
	const BattleAttackInfo &, vstd::RNG &);
/// Rejects stale or mismatched receipts before changing the attack descriptor.
DLL_LINKAGE bool bindAttackBaseDamageRoll(const AttackBaseDamageRoll &, BattleAttackInfo &);
