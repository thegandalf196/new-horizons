/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN

class CGHeroInstance;
class JsonNode;
namespace battle { class Unit; }

/// Where the penetration of one magical hit comes from under the Resistance
/// rules, in flat points. The resolver adds the dealer's own
/// RESISTANCE_PENETRATION bonuses and clamps the total to the captured cap.
namespace resistance
{
inline constexpr int32_t SPELL_PENETRATION_BASIS_POINTS = 1000;
inline constexpr int32_t ARCHMAGE_PENETRATION_BASIS_POINTS = 500;
/// Annihilator: Disintegrate pierces 10 more points.
inline constexpr int32_t ANNIHILATOR_PENETRATION_BASIS_POINTS = 1000;
/// Overwhelming Formula: the side's first hostile damaging spell of the combat pierces 15 more points.
inline constexpr int32_t OVERWHELMING_FORMULA_PENETRATION_BASIS_POINTS = 1500;
inline constexpr int32_t CAPACITOR_PENETRATION_CEILING_BASIS_POINTS = 1500;

/// What the casting hero's perks give a hostile cast of this spell: Spell
/// Penetration 10, Archmage 5 on the levels it covers. Computed once per cast.
DLL_LINKAGE int64_t heroCastPenetrationBasisPoints(const CGHeroInstance * hero, const JsonNode & magicRules, SpellID spell);

/// What is stored on the target and serves every magical hit against it: the
/// Arcane Capacitor charge, at most 15, and the marks that open it to magic.
DLL_LINKAGE int64_t storedPenetrationBasisPoints(const battle::Unit & target);
}

VCMI_LIB_NAMESPACE_END
