/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>
#include <optional>
class JsonNode;
class CGHeroInstance;
class CSpell;
namespace battle { class Unit; }
namespace spells { class Caster; }

/// How the bonuses to the damage of a hero's spell combine, by spellDamageBonusesCombine of the magic rules.
///
/// "add": no bonus multiplies another. A bonus to the Spell Power part of a spell counts for that part only,
/// a bonus to the whole damage counts for the fixed part and the bare Spell Power part:
///   fixed x (1 + whole) + power x (1 + powerBonuses + whole).
/// "multiply", and rules without the setting: every stage multiplies the result of the stage before.
/// What the target does to the damage multiplies in both.
namespace newHorizonsSpellDamage
{
constexpr int BASIS_POINTS = 10000;
/// Where a stored effect or an obstacle keeps HitBonuses::counted of the cast that left it.
constexpr const char * CAPTURED_COUNTED = "spellDamageBonusPart";

DLL_LINKAGE bool bonusesAdd(const JsonNode & rules);

/// The factors of the Spell Power part, in the form the damage formulas take them.
struct DLL_LINKAGE PowerBonuses
{
	int32_t coefficientBasisPoints = BASIS_POINTS;
	int32_t empowerPercent = 0;
	int32_t specialtyPercent = 0;
};
/// With "add" everything is in the coefficient and the other two are zero.
DLL_LINKAGE PowerBonuses powerBonuses(const JsonNode & rules, int32_t coefficientBasisPoints,
	int32_t perkPercent, int32_t empowerPercent, int32_t specialtyPercent);

/// The bonuses to the whole damage of one hit, for rules that add.
struct DLL_LINKAGE HitBonuses
{
	/// The part of the raw damage that is itself a bonus. No percentage counts for it.
	int64_t counted = 0;
	/// Without the bonuses that wholeDamagePercent reads.
	int32_t basisPoints = 0;
};
/// Nothing when the rules multiply, and for a caster whose damage is not a hero's spell.
DLL_LINKAGE std::optional<HitBonuses> hitBonuses(const JsonNode & rules, const spells::Caster * caster,
	int64_t counted, int32_t basisPoints);
/// The same for damage that a stored effect deals, from the record that its cast left.
DLL_LINKAGE std::optional<HitBonuses> storedHitBonuses(const JsonNode & rules, const spells::Caster * caster,
	const JsonNode * captured);
DLL_LINKAGE int64_t storedCounted(const JsonNode & captured);
/// For a number in the spellbook, which knows no target.
DLL_LINKAGE std::optional<HitBonuses> previewBonuses(const JsonNode & rules, const CGHeroInstance & hero,
	const CSpell & spell, int64_t counted);

/// The spellbook's number of a hit: previewBonuses, or the multiplying stages without them.
DLL_LINKAGE int64_t previewDamage(const CGHeroInstance & hero, const CSpell & spell, int64_t raw,
	const std::optional<HitBonuses> & added, int32_t finalMultiplierPercent = 100);

/// What a status keeps to deal later, and the part of it that later bonuses do not count for.
struct DLL_LINKAGE StatusDamage
{
	int64_t damage = 0;
	int64_t counted = 0;
};

/// Spell damage, element and specialty bonuses that the caster has for this spell against this target.
DLL_LINKAGE int32_t wholeDamagePercent(const CSpell & spell, const spells::Caster & caster, const battle::Unit * target);
DLL_LINKAGE int64_t increased(int64_t raw, const HitBonuses & bonuses);
}
