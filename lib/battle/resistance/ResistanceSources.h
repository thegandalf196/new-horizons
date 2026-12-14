/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"
#include "../../bonuses/BonusCustomTypes.h"

#include <functional>
#include <string_view>

VCMI_LIB_NAMESPACE_BEGIN

struct DamageAttackInfo;

/// The sources of Melee and Ranged Resistance that do not arrive as RESISTANCE
/// bonuses: what a hero's Skills, perks, Orders and specialties, the stance of
/// the defender and the battlefield give one attack. The payload of the attack
/// carries each of them the way the older physical protection computed it;
/// under the Resistance rules this table gives each its own name, the kinds it
/// protects against and its final value, and the older stage reads none of them.
///
/// CI/check_resistance_sources.py compares this table, the payload and the
/// game data with CI/resistance_sources.json, so a protection that is added
/// later cannot stay outside both lists.
namespace resistance
{
enum class PhysicalSource : uint8_t
{
	ARMORER,
	FORMATION_FIGHTING,
	PAVISE,
	BASTION,
	BATTLECRAFT_DEFEND,
	BULWARK,
	MIREBORN,
	SHARED_COVER,
	HOLDOUT,
	IMMOVABLE,
	HOLD_THE_LINE,
	RIPOSTE,
	PROTECT,
	SHIELD_OF_FAITH,
	CRISIS_COMMAND,
	STONEBOUND,
	BEDROCK,
	HEAVENLY_GALE,
	UNYIELDING_BONES,
	USE_THE_GROUND,
	GRAVEPLATE,
	STONE_SENTINEL,
	IRON_HIDE,
	ARCANE_BULWARK,
	COVERING_FIRE,
	DAPPLED_COVER,
	LUCKY_RECOVERY,
	PHANTOM_FORM,
	HARDENED,
	// Penetration: points the attack removes after the cap.
	BREAKTHROUGH,
	ARCANE_SUPREMACY,
	FEATHERED_FEINT,
	COUNT
};

enum class SourceRole : uint8_t
{
	RESISTANCE,
	PENETRATION
};

struct PhysicalSourceRow
{
	PhysicalSource id;
	/// Stable name, the key of the source in CI/resistance_sources.json and in
	/// the text identifier `newHorizons.resistance.source.<name>`.
	std::string_view name;
	/// English name, shown until a translation of the text identifier exists.
	std::string_view label;
	SourceRole role;
	bool melee;
	bool ranged;
	/// Tied to the Defend stance: counted only while countsAsDefending() holds.
	bool whileDefending;
};

DLL_LINKAGE const PhysicalSourceRow & row(PhysicalSource source);

/// The one reading of "is Defending" that every stance source shares. Today
/// it is the Defend state the payload was prepared with; narrowing it (to a
/// stack that Defended without moving, say) is a change to this function only.
DLL_LINKAGE bool countsAsDefending(const DamageAttackInfo & attack);

using PhysicalSourceVisitor = std::function<void(PhysicalSource, int32_t basisPoints)>;

/// Calls the visitor once for each source of the role that gives this attack
/// more than nothing, in table order, with its final value in basis points.
DLL_LINKAGE void visitPayloadSources(const DamageAttackInfo & attack, Kind kind, SourceRole role,
	const PhysicalSourceVisitor & visitor);

/// Sum of the role's sources for this attack. Builds no list and names nothing.
DLL_LINKAGE int64_t payloadBasisPoints(const DamageAttackInfo & attack, Kind kind, SourceRole role);

/// The source's own identifier among the custom bonus sources, so that the
/// interface can tell two sources of one Skill apart.
DLL_LINKAGE BonusSourceID sourceIdOf(PhysicalSource source);

/// Player-facing name of a payload source.
DLL_LINKAGE std::string payloadSourceLabel(PhysicalSource source);

/// Defense that Battlefield Mastery adds to the Defend it would have doubled.
constexpr int16_t MASTERY_DEFENSE = 4;

/// How much weaker a retaliation is because of what provoked it, in basis
/// points of its damage: the strongest of Feint (at most 50%), Evasive Flight
/// (at most 30%), Startle (50%) and Dauntless Assault (at most 50%), and never
/// more than 50%. This is the one modifier of the retaliating stack's output
/// and no Resistance; it is not capped with Resistance and penetration does
/// not touch it.
DLL_LINKAGE int weakenedRetaliationBasisPoints(const DamageAttackInfo & attack);

/// The value of a specialty that grows with the hero's level under the
/// Resistance rules: base + 0.5 points per level, up to the ceiling.
/// What Startle left of a retaliation as a multiplier of its own, percent
/// (newHorizonsSylvanAmbush::STARTLE_RETALIATION_PERCENT); used where a prepared
/// attack meets no Resistance.
inline constexpr int STARTLE_OLDER_RETALIATION_PERCENT = 50;
DLL_LINKAGE int32_t levelGrownBasisPoints(int32_t baseBasisPoints, int heroLevel, int32_t ceilingBasisPoints);

/// Heavenly Gale's Ranged Resistance from the value the spell carries today,
/// min(80%, 50% + 0.15% x Spell Power) in basis points: min(35, 25 + 0.10 x
/// Spell Power). The spell's own data takes the final formula when content
/// flips; until then the Spell Power is read back from the older value.
DLL_LINKAGE int32_t heavenlyGaleBasisPoints(int32_t olderBasisPoints);
}

VCMI_LIB_NAMESPACE_END
