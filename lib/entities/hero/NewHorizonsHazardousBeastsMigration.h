/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsPerkTypes.h"
#include <vector>

class JsonNode;

/// Load-time upgrade of captures from before Handling of Hazardous Beasts (format 1211 and
/// earlier). The Fortress Skill keeps its identifier, new-horizons:bulwarkOfTheMire, and takes
/// the shipped Hazardous Beasts block; Shroud of Nighon takes its shipped block, where Permanent
/// Shadow replaces Vanish. Bulwark perks are refunded; their tiers reopen as offers.
/// All functions are pure: the caller validates every result before mutating state.
namespace newHorizonsBeastsMigration
{
/// A perk capture with the Fortress Skill and without the Hazardous Beasts marker.
DLL_LINKAGE bool needsMigration(const JsonNode & capturedPerks);
/// The captured registry with the shipped Fortress and Shroud blocks and the marker.
DLL_LINKAGE JsonNode migratedPerkRules(const JsonNode & capturedPerks, const JsonNode & shippedPerks);
/// Development rules (world or one hero's) whose starting perk rows name a perk the migration
/// removes take the shipped rows for those heroes.
DLL_LINKAGE JsonNode migratedDevelopment(const JsonNode & captured, const JsonNode & shippedWorld);

struct DLL_LINKAGE SelectionMigration
{
	std::vector<newHorizonsHeroes::PerkSelection> selections;
	int refunded = 0; ///< Bulwark perks dropped
	int mapped = 0; ///< Vanish selections that became Permanent Shadow
};
DLL_LINKAGE SelectionMigration migratedSelections(const std::vector<newHorizonsHeroes::PerkSelection> & selected);
}
