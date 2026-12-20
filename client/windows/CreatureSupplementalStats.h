/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

class CStackInstance;
class CStack;
class CGHeroInstance;
class JsonNode;

namespace creatureSupplementalStats
{
struct Retaliations
{
	int32_t available = 0;
	int32_t total = 0;
	bool unlimited = false;
};

struct Readout
{
	Retaliations retaliations;
	std::optional<int> physicalReductionBasisPoints;
	std::optional<int> magicalReductionBasisPoints;
	/// Common baseline plus ANY-school protection read only by spells and abilities.
	std::optional<int> spellMagicalReductionBasisPoints;
	int magicResistancePercent = 0;
	/// Under the Resistance rules: Melee, Ranged and Magic Resistance as the
	/// stack shows them (capped, no penetration, nothing a single attack adds).
	std::optional<std::array<int32_t, 3>> resistanceBasisPoints;
};

/// Informational target-side baseline, not a hypothetical attack. Range- and
/// attacker-specific protection is excluded from the physical percentage.
/// Magical protection includes only reductions shared by ordinary magical
/// attacks and spells; school- and spell-specific effects are excluded. The
/// spell value adds all-school spell/ability-only protection (Golem, Wisp).
Readout query(const CStackInstance & armyStack, const CStack * battleStack,
	const CGHeroInstance * hero, const JsonNode & magicRules);
std::string remainingOfTotal(int64_t available, int64_t total);
std::string retaliationText(const Retaliations & value);
std::string percentageText(int basisPoints);
/// Row text: the common value, or the higher spell-only value marked with "*".
std::string magicalProtectionText(const Readout & readout);
/// True when spells and abilities meet more protection than magical attacks.
bool hasSpellOnlyMagicalProtection(const Readout & readout);
}
