/*
 * NewHorizonsCapabilityRules.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "NewHorizonsLeadership.h"
#include "NewHorizonsCommandRules.h"
#include "../../constants/EntityIdentifiers.h"
#include "../../json/JsonNode.h"

namespace newHorizonsHeroes
{
constexpr int CAPABILITY_RULESET_VERSION = 7;

struct DLL_LINKAGE SiegeCapabilities
{
	// Legacy Artillery/Ballistics/First Aid projection. These remain populated
	// for old snapshots and are intentionally not consulted by ruleset v3.
	int artilleryRank = 0;
	int ballisticsRank = 0;
	int firstAidRank = 0;
	int ballistaDamageMultiplier = 1;
	int ballistaControlChance = 0;
	int catapultControlChance = 0;
	int firstAidControlChance = 0;
	// Canonical New Horizons War Machines projection. The zero/default values
	// preserve source compatibility for callers that only understand legacy
	// capability fields; ruleset v3 fills these from its saved rank tables.
	int warMachinesRank = 0;
	int siegeRating = 0;
	int ballistaDamage = 50;
	int catapultStructuralDamage = 100;
	int firstAidHealing = 75;
	int defensiveTowerDamage = 60;
	// Quartermaster captures: Supply scales the Tent and Cart, and Quartermaster
	// Basic grants Tent control. Older captures project Supply from Siege.
	int quartermasterRank = 0;
	int supplyRating = 0;
};

struct DLL_LINKAGE LeadershipSlotCapacity
{
	int leadership = 0;
	int requirement = 0;
	int maximum = 0;

	bool accepts(int count) const { return count >= 0 && count <= maximum; }
};

/// Independent identity from primary growth: an older growth hero must not adopt
/// new capacity/siege rules merely because current installed defaults enable them.
DLL_LINKAGE void validateCapabilityRules(const JsonNode & rules, bool requireAllClasses);
DLL_LINKAGE void validateResolvedCapabilityRules(const JsonNode & rules);
DLL_LINKAGE JsonNode resolveCapabilityRules(const JsonNode & rules, HeroClassID heroClass);
/// V5 and any explicit armyCommand policy retire numerical Leadership entirely.
DLL_LINKAGE bool usesLegacyLeadership(const JsonNode & rules);
/// New efficiency policy is validated on capture/load, not on each attack.
DLL_LINKAGE void validateLeadershipEfficiencyPolicy(const JsonNode & leadership, bool resolved);
DLL_LINKAGE JsonNode resolveLeadershipEfficiencyMetadata(const JsonNode & leadership);
/// Load-time repair of the derived Leadership tables in a resolved capture: recomputed from the
/// captured authored inputs and the current creature library. Throws when a saved row disagrees
/// with that derivation or names an unknown creature. Adding a creature keeps old saves loadable.
DLL_LINKAGE JsonNode refreshLeadershipEfficiencyMetadata(const JsonNode & leadership);
DLL_LINKAGE JsonNode refreshResolvedCapabilityRules(JsonNode rules);
DLL_LINKAGE void validateLeadershipEfficiencySerialization(const JsonNode & rules, bool supported);
/// Distinguishes world tables from resolved hero captures, including V5 without classProfiles.
DLL_LINKAGE bool isWorldCapabilityRules(const JsonNode & rules);

/// These require a nonempty resolved snapshot, not current installation defaults.
/// Skill ranks are original NONE..EXPERT; later mastery choices are separate state.
DLL_LINKAGE LeadershipCapacity capabilityLeadership(const JsonNode & resolvedRules,
	int level, int leadershipRank, uint64_t used);
/// Historical v2-v4 Leadership is a per-slot limit. Current Command captures
/// return zero rating/growth/requirement and no slot capacity, never old values.
/// A zero historical requirement means the creature is outside its saved table.
DLL_LINKAGE int capabilityLeadershipRating(const JsonNode & resolvedRules, int level);
DLL_LINKAGE int capabilityLeadershipPerLevel(const JsonNode & resolvedRules);
DLL_LINKAGE int capabilityCreatureLeadershipRequirement(const JsonNode & resolvedRules, CreatureID creature);
DLL_LINKAGE std::optional<LeadershipSlotCapacity> capabilityLeadershipSlot(
	const JsonNode & resolvedRules, int level, CreatureID creature);
DLL_LINKAGE int capabilityBallistaMultiplier(const JsonNode & resolvedRules, int artilleryRank);
DLL_LINKAGE int capabilitySiegeRating(const JsonNode & resolvedRules, int warMachinesRank);
DLL_LINKAGE int capabilitySiegeOutput(const JsonNode & resolvedRules, int siegeRating, const std::string & output);
DLL_LINKAGE int capabilityDirectControlChance(const JsonNode & resolvedRules, int warMachinesRank);
/// Saved ruleset v4 shop inventory. Legacy snapshots return an empty vector.
DLL_LINKAGE std::vector<ArtifactID> capabilityWarMachineShopInventory(const JsonNode & rules);
/// Returns a saved-rules shop price only for an artifact in the v4 ordinary inventory.
DLL_LINKAGE std::optional<int> capabilityWarMachineShopPrice(
	const JsonNode & rules, FactionID faction, ArtifactID artifact, int ordinaryPrice);
/// Explicit saved opt-in; absent markers retain legacy count-based conversion.
DLL_LINKAGE std::optional<int> capabilitySkeletonTransformerHealthPercent(const JsonNode & rules);
/// Optional captured per-artifact daily recovery; absence retains legacy bonuses.
DLL_LINKAGE std::optional<int> capabilityArtifactManaRegeneration(
	const JsonNode & rules, ArtifactID artifact, int maximumMana);
/// Presence is a representation change even when configured values equal legacy.
DLL_LINKAGE void validateArtifactManaRegenerationSerialization(const JsonNode & rules, bool supported);
struct DLL_LINKAGE GlyphsOfFearAura
{
	int radius = 0;
	int morale = 0;
};
DLL_LINKAGE std::optional<GlyphsOfFearAura> capabilityGlyphsOfFearAura(const JsonNode & rules);
DLL_LINKAGE void validateGlyphsOfFearSerialization(const JsonNode & rules, bool supported);
}
