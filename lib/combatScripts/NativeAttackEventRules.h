/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt and AUTHORS. */
#pragma once

#include "../battle/BattleHex.h"

class CBattleInfoCallback;
class CSpell;
class JsonNode;
namespace battle
{
class Unit;
}

/// The rules of the attack-event reactions that the server runs and attack forecasts walk:
/// one place for both, so the walk reads what the reaction does.
namespace nativeAttackEventRules
{
/// Whether Fire Shield's fire leaves `unit` unharmed.
DLL_LINKAGE bool fireImmune(const battle::Unit & unit);
/// Fire Shield's return on `attacker` before the spell's own adjustments: the bearer's strongest
/// rate, its own or `parameterPercent`, of what the blow would have dealt without defences,
/// capped at the health the bearer had. Nothing unless the attacker stands beside the bearer;
/// an invalid position is where the unit stands.
DLL_LINKAGE int64_t fireShieldBase(const CBattleInfoCallback & battle, const battle::Unit & bearer,
	const battle::Unit & attacker, int64_t healthBefore, int64_t beforeDefense, int64_t parameterPercent,
	BattleHex attackerPos = BattleHex::INVALID, BattleHex bearerPos = BattleHex::INVALID);
/// The damage of a stored effect's `spell` from `source` on `target`, as the battle adjusts it
/// now; `penetration` is what the casting hero's spells pierced when the effect was stored.
DLL_LINKAGE int64_t delayedSpellDamage(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & source, const battle::Unit & target, int64_t rawDamage, const JsonNode & penetration);
/// What a Death Stare names as its situation: melee, or a shot and the penalties it suffers.
DLL_LINKAGE std::string deathStareSituation(const CBattleInfoCallback & battle, const battle::Unit & self,
	const battle::Unit & other, bool ranged);
/// Whether a passive cast of `spell` by `caster` can take on `recipient`.
DLL_LINKAGE bool receptive(const CBattleInfoCallback & battle, const battle::Unit & caster, const CSpell & spell,
	const battle::Unit & recipient);
}
