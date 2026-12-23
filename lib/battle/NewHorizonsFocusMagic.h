/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../bonuses/Bonus.h"
#include <vector>

namespace battle { class Unit; }
namespace newHorizonsFocusMagic
{
inline constexpr const char * SPELL = "new-horizons:focusMagic";
inline constexpr int MAX_CHARGES = 3;
inline constexpr int DEFAULT_RANGE = 6;
inline constexpr int SUPERIOR_MAGIC_PENETRATION_BP = 1500;
DLL_LINKAGE int rangedAttackBonusForRank(int effectLevel);
DLL_LINKAGE int ammoForRank(int effectLevel);
DLL_LINKAGE bool isEnchantmentRecord(const Bonus & bonus);
/// Native boundary receipt; typed value admission must validate before retaining.
DLL_LINKAGE std::vector<Bonus> nativeRecords(const battle::Unit & unit);
DLL_LINKAGE bool isChargeMarker(const Bonus & bonus);
DLL_LINKAGE int charges(const battle::Unit & unit);
DLL_LINKAGE bool active(const battle::Unit & unit);
DLL_LINKAGE bool converted(const battle::Unit & unit);
DLL_LINKAGE std::vector<Bonus> enchantment(const battle::Unit & unit, SpellID spell, int32_t additionalRangedPercent = 0);
/// Beta 26 Focus Magic: the Ranged Attack given (focusRangedAttack of the cast), 3/4/5 ordinary ammo, Range 6 if none,
/// Magic Shot, and Superior Magic Shot (+15% Magic Penetration) when already bearing Magic Shot.
DLL_LINKAGE std::vector<Bonus> magicShotEnchantment(const battle::Unit & unit, SpellID spell, int effectLevel, int rangedAttack);
/// The same with the rank's own Ranged Attack.
DLL_LINKAGE std::vector<Bonus> magicShotEnchantment(const battle::Unit & unit, SpellID spell, int effectLevel);
/// Shots a stack counts as spent once a new cast replaced its records. Its own ammo is
/// spent first, so a recast fills up what the last cast gave and never adds to it.
DLL_LINKAGE int spentShotsAfterCast(const battle::Unit & unitBeforeCast);
struct DLL_LINKAGE Consumption
{
	std::vector<Bonus> remove;
	std::vector<Bonus> add;
};
/// One accepted ranged strike, including a miss/zero damage. Never called for melee.
DLL_LINKAGE Consumption consume(const battle::Unit & unit);
}
