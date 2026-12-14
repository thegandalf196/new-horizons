/*
 * MagicalDamageReduction.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include "../../Global.h"
#include "../battle/BattleSide.h"

#include <cstdint>
#include <optional>
#include <vector>

class JsonNode;
class IBattleInfo;

class CSpell;
class IBonusBearer;
class CStackInstance;
class CGHeroInstance;
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace spells
{
struct DLL_LINKAGE CapturedOverwhelmingFormula
{
	BattleSide side;
	uint64_t token = 0;

	bool operator==(const CapturedOverwhelmingFormula &) const = default;
};

/// Both metadata fields must be valid. Tokens use canonical decimal strings
/// so Lua's floating-point number representation cannot lose cast identity.
DLL_LINKAGE std::optional<CapturedOverwhelmingFormula> capturedOverwhelmingFormula(const JsonNode & captured);
/// Formula contributes 50% dynamically only when the battle admits its saved
/// token. Missing context retains the historical captured-array behavior.
/// Malformed ordinary contributors retain their fail-closed behavior; invalid
/// Formula metadata contributes no 50% while valid ordinary sources remain.
DLL_LINKAGE std::vector<int> capturedMdrPenetrations(const JsonNode & captured, uint32_t targetUnitId,
	const IBattleInfo * battle = nullptr);
struct DLL_LINKAGE MagicalDamageReductionResult
{
	int64_t damageWithoutPenetration = 0;
	int64_t damageWithPenetration = 0;

	bool operator==(const MagicalDamageReductionResult &) const = default;
};

/// Applies independent magical-damage reductions and optional relative
/// penetration to raw damage. Independent reductions multiply, aggregate MDR
/// is capped at 95%, and penetration reduces that capped aggregate rather than
/// subtracting percentage points. Both returned damage values are floored once
/// after the complete product is evaluated.
DLL_LINKAGE MagicalDamageReductionResult calculateMagicalDamageReduction(
	int64_t rawDamage, const std::vector<int> & independentReductionsPercent, int penetrationPercent);

/// Basis-point counterpart. Use this when a reduction source carries fractional
/// percentage points, such as Iron Discipline's captured magical reduction.
DLL_LINKAGE MagicalDamageReductionResult calculateMagicalDamageReductionBasisPoints(
	int64_t rawDamage, const std::vector<int> & independentReductionsBasisPoints, int penetrationPercent);

/// Independent penetration sources multiply their remaining fractions exactly;
/// damage is floored only after both reduction and penetration products.
DLL_LINKAGE MagicalDamageReductionResult calculateMagicalDamageReduction(
	int64_t rawDamage, const std::vector<int> & independentReductionsPercent,
	const std::vector<int> & independentPenetrationsPercent);
DLL_LINKAGE MagicalDamageReductionResult calculateMagicalDamageReductionBasisPoints(
	int64_t rawDamage, const std::vector<int> & independentReductionsBasisPoints,
	const std::vector<int> & independentPenetrationsPercent);
/// Informational common baseline for spells AND ordinary magical creature
/// attacks. Triggered abilities retain their own context-specific final stages.
/// Includes intrinsic protection, current-controller Spellward and
/// recognized battle army projections; the live overload also applies qualified
/// common incoming Order mitigation once. Uses the existing MDR cap/product,
/// target-side penetration and nearest displayed basis point. No attacker/cast.
/// Spell/ability-only ANY-school bonuses, school/element/spell-specific effects,
/// Water Veil, immunity and Magic Resistance chance are intentionally excluded.
/// Unsupported historical magic profiles have no current baseline.
DLL_LINKAGE std::optional<int> commonMagicalProtectionBasisPoints(const CStackInstance & armyStack,
	const CGHeroInstance * controllerHero, const JsonNode & magicRules);
DLL_LINKAGE std::optional<int> commonMagicalProtectionBasisPoints(const CBattleInfoCallback & battle,
	const battle::Unit & target);
/// The common baseline plus ANY-school spell/ability-only protection, such as Golem
/// and Wisp Magical Damage Reduction. Spells and triggered magical abilities read
/// these bonuses; ordinary magical creature attacks do not. School/element/
/// spell-specific effects, Water Veil, immunity and resistance chance stay excluded.
DLL_LINKAGE std::optional<int> spellMagicalProtectionBasisPoints(const CStackInstance & armyStack,
	const CGHeroInstance * controllerHero, const JsonNode & magicRules);
DLL_LINKAGE std::optional<int> spellMagicalProtectionBasisPoints(const CBattleInfoCallback & battle,
	const battle::Unit & target);
/// Pure extraction of the prior spell-school source collection; query order is preserved.
DLL_LINKAGE std::vector<int> collectMagicalDamageReductionSources(const CSpell & spell, const battle::Unit * target,
	int magicalDamageReductionBasisPoints, int perkMagicalDamageReductionBasisPoints, bool fractional);
/// Generic target-side relative penetration. No source/hero identity dispatch.
DLL_LINKAGE std::vector<int> targetMdrPenetrations(const battle::Unit & target);
DLL_LINKAGE int64_t applyTargetMdrPenetration(const battle::Unit & target, int64_t raw, int64_t mitigated);
/// Arcane Capacitor: lowers the reduction the target actually received by its shred, in
/// percentage points of the raw damage, down to no reduction. Never adds vulnerability.
DLL_LINKAGE int64_t applyMagicalProtectionShred(const battle::Unit & target, int64_t raw, int64_t mitigated);
/// The reduction stage of a spell under the multiplicative rules, as
/// the spell's damage adjustment ran it: sources, penetrations of the cast and of
/// the target, the fold and the shred. Not run for a hit that Magic Resistance resolves.
DLL_LINKAGE int64_t applyIndependentSpellReduction(const CSpell & spell, const battle::Unit * target, int64_t raw,
	int ignoreSpellDamageReductionPercent, int magicalDamageReductionBasisPoints, int perkMagicalDamageReductionBasisPoints,
	bool fractional, const std::vector<int> & independentPenetrationsPercent);
DLL_LINKAGE int64_t applyLegacyMagicalDamageReduction(const CSpell & spell, const battle::Unit * target,
	const IBonusBearer * bearer, int64_t raw, int ignoreSpellDamageReductionPercent, int magicalDamageReductionBasisPoints);

}
