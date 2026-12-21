/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../bonuses/BonusCustomTypes.h"

#include <array>
#include <cstdint>

VCMI_LIB_NAMESPACE_BEGIN

class IBonusBearer;

/// The abilities and perks of Handling of Hazardous Beasts, the Fortress faction Skill.
///
/// Each is a BEAST_ABILITY bonus whose subtype names it and whose value is its
/// potency in percent: a Skill rank or a perk that unlocks it gives 100, a perk
/// that strengthens it adds to that (Frenzied Appetite +50, for instance). The
/// bonuses are data (config/newHorizonsSkills.json ranks, config/newHorizonsPerks.json
/// perks) with creature or faction limiters; the rules ask only `potency` or `has`.
namespace beastAbility
{
enum class Ability : int32_t
{
	CANNIBALISM,
	CAUDAL_AUTOTOMY,
	PARASITISM,
	LIVING_STONE,
	DEATH_INCARNATE,
	OVIPOSITION,
	IMMORTAL_FLESH,
	PATIENT_STALKERS,
	LEECHING_PARASITES,
	NATURAL_VENOM,
	DOMESTICATION,
	SURVIVAL_OF_THE_FITTEST,
	/// Hidden marker on the hero: the Skill's rank, 1 to 3. Not an ability; limiters read it.
	SKILL_RANK,
	/// Retired (Cannibalism became an action): no longer recorded; kept so later subtypes keep
	/// their numbers.
	CANNIBALISM_FEAST,
	/// Hidden battle record on Wyverns that Held: eggs to hatch at their next activation.
	OVIPOSITION_CLUTCH,
	/// Hidden battle record on Wyverns: how many have hatched from them this battle.
	OVIPOSITION_HATCHED,
	/// Hidden battle record on a hatched brood: the unit id of the Wyverns it hatched from.
	OVIPOSITION_BROOD,
	/// Hidden battle record on an infested stack, one per infesting fly stack (its stacking tag
	/// names that stack): the flies of its latest hit; their type is the record's source.
	PARASITISM_INFESTATION,
	/// The same, when the infesting flies' hero has Leeching Parasites: the flies that bleed it.
	PARASITISM_LEECH,
	/// Hidden battle record on a dead or dying infested stack: thousandths of Health of flies to hatch.
	PARASITISM_POOL,
	/// Hidden battle record on a side's fly brood: the side.
	PARASITISM_BROOD,
	COUNT
};

/// Subtype identifiers in Ability order, registered as builtin "bonusSubtype"
/// names: JSON writes "subtype": "cannibalism".
DLL_LINKAGE const std::array<const char *, static_cast<size_t>(Ability::COUNT)> & identifiers();

DLL_LINKAGE BonusSubtypeID subtypeFor(Ability ability);

/// The bearer's potency for the ability in percent; 0 when it does not have it.
/// Below 100 (a strengthening perk without the unlocking rank) counts as 0.
DLL_LINKAGE int32_t potency(const IBonusBearer & bearer, Ability ability);

DLL_LINKAGE bool has(const IBonusBearer & bearer, Ability ability);

/// `base` scaled by the bearer's potency: base x potency / 100, rounded down.
DLL_LINKAGE int64_t scaled(const IBonusBearer & bearer, Ability ability, int64_t base);
}

VCMI_LIB_NAMESPACE_END
