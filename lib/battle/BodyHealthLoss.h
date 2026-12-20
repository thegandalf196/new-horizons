/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
struct BattleAttackInfo;
struct DamageEstimation;
namespace battle
{
class Unit;
enum class DamageProvenance : uint8_t;
/// Creature strike classification shared by the damage packet and its preview.
DLL_LINKAGE DamageProvenance strikeProvenance(const Unit * attacker, bool physical);
/// Standard applied-damage receipt already includes clamping and eligible Guardian absorption.
/// Excludes only the captured prehit temporary pool; never infer from net post-Rebirth HP.
DLL_LINKAGE int64_t bodyHealthLoss(int64_t alreadyAppliedDamage, int64_t prehitTemporaryHealth);
/// Raw attack damage still includes absorbed shield HP, but those HP cannot kill creatures.
void adjustShieldedCasualtyRange(const BattleAttackInfo & attack, DamageEstimation & estimate);
}
