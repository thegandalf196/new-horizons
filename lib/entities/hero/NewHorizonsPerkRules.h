/*
 * NewHorizonsPerkRules.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in the main folder
 *
 */
#pragma once

#include "../../json/JsonNode.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nativeRules { class PreparedPilotPerks; }

namespace newHorizonsHeroes
{
/// The canonical registry is deliberately data-only.  The engine validates
/// its shape and identities, but does not assign meanings to individual
/// perks or effect payloads.
constexpr int PERK_MIN_RULESET_VERSION = 1;
constexpr int PERK_RULESET_VERSION = 2;
constexpr int PERK_SCHEMA_VERSION = 1;
constexpr int PERK_OFFER_WEIGHT_POLICY_VERSION = 2;
constexpr int PERK_PROGRESSION_POLICY_VERSION = 2;
constexpr double PERK_DEFAULT_MAXIMUM_PREFERENCE_RATIO = 2.0;
constexpr int PERK_OFFER_NORMALIZATION_MATH_VERSION = 1;
constexpr unsigned PERK_OFFER_WEIGHT_FRACTION_BITS = 32;
constexpr int PERK_MAX_SKILL_CHOICES = 2;
constexpr int PERK_MAX_PERK_CHOICES = 2;
/// The Version 1.0 contract allows at most three learned perks per Skill.
constexpr int PERK_MAX_PERKS_PER_SKILL = 3;
constexpr size_t PERK_LEGACY_SKILL_COUNT = 31;
constexpr size_t PERK_CANONICAL_SKILL_COUNT = 32;
/// The captured Warcasting policy adds new-horizons:warcast as the 33rd Skill.
constexpr size_t PERK_WARCAST_SKILL_COUNT = 33;
/// The captured Quartermaster policy adds new-horizons:quartermaster as the 34th Skill.
constexpr size_t PERK_QUARTERMASTER_SKILL_COUNT = 34;
/// Upper bound of any captured roster, for iteration limits.
constexpr size_t PERK_MAX_SKILL_COUNT = PERK_QUARTERMASTER_SKILL_COUNT;
constexpr size_t PERK_CANONICAL_POOL_SIZE = 10;
constexpr size_t PERK_BASIC_POOL_SIZE = 4;
constexpr size_t PERK_ADVANCED_POOL_SIZE = 4;
constexpr size_t PERK_EXPERT_POOL_SIZE = 2;

struct DLL_LINKAGE PerkDefinition
{
	std::string id;
	std::string name;
	std::string requiredRank;
	std::string description;
	JsonNode effect;
	std::string details;

	bool operator==(const PerkDefinition &) const = default;

	template<typename Handler> void serialize(Handler & h)
	{
		h & id;
		h & name;
		h & requiredRank;
		h & description;
		h & effect;
		h & details;
	}
};

struct DLL_LINKAGE SkillDefinition
{
	std::string id;
	std::string name;
	std::string domain;
	std::string availability;
	std::string description;
	JsonNode ranks;
	std::vector<PerkDefinition> perks;
	std::string details;

	const std::string & rankDetails(std::string_view rank) const
	{
		static const std::string empty;
		const auto & value = ranks[std::string(rank)]["details"];
		return value.isString() ? value.String() : empty;
	}

	bool operator==(const SkillDefinition &) const = default;

	template<typename Handler> void serialize(Handler & h)
	{
		h & id;
		h & name;
		h & domain;
		h & availability;
		h & description;
		h & ranks;
		h & perks;
		h & details;
	}
};

DLL_LINKAGE bool usesSylvanTactics(const JsonNode & rules);
DLL_LINKAGE bool usesSylvanTacticsV2(const JsonNode & rules);
/// Mixed roster family: policy 3, its policy-4 revision and the policy-5 Ambush roster.
DLL_LINKAGE bool usesSylvanTacticsV3(const JsonNode & rules);
/// Revised Dappled Cover, Quick Redeployment and Hunting Pack.
DLL_LINKAGE bool usesSylvanTacticsV4(const JsonNode & rules);
/// Ambush family (policies 5 and 6): Concealment on Wait and Ambush strikes.
DLL_LINKAGE bool usesSylvanTacticsV5(const JsonNode & rules);
/// Policy 6: Fleetfoot grants its Speed after each Wait, through the resumed activation.
DLL_LINKAGE bool usesSylvanFleetfootAfterWait(const JsonNode & rules);
/// Support-machine policy 2 and Sylvan Tactics policy 6 captures need
/// NEW_HORIZONS_REINFORCED_MACHINES; older formats cannot hold them.
DLL_LINKAGE bool requiresReinforcedMachinesFormat(const JsonNode & rules);
DLL_LINKAGE void validateSylvanTacticsSerialization(const JsonNode & rules, bool supported);
/// Ambush captures need NEW_HORIZONS_SYLVAN_AMBUSH; older formats cannot hold them.
DLL_LINKAGE bool requiresSylvanAmbushFormat(const JsonNode & rules);
/// Captured Spellcraft policy 2: Precise Casting halves hostile resistance instead of
/// protecting a friendly area centre. Absence keeps the historical effect.
DLL_LINKAGE bool usesResistancePreciseCasting(const JsonNode & rules);

DLL_LINKAGE bool usesPerkRules(const JsonNode & rules);
DLL_LINKAGE bool usesUnifiedSkillProgression(const JsonNode & rules);
DLL_LINKAGE bool usesFourOfferProgression(const JsonNode & rules);
DLL_LINKAGE void validateHeroProgressionPolicy(const JsonNode & rules);
DLL_LINKAGE bool usesPersistentHeroProgression(const JsonNode & rules);
/// Strict captured {version:1} marker; absence retains the historical 31-Skill roster.
DLL_LINKAGE bool usesCommandAuthorityPolicy(const JsonNode & rules);
/// Strict captured {version:1} marker for the 33-Skill roster with Warcasting
/// (new-horizons:warcast). It requires the Command/Authority marker.
DLL_LINKAGE bool usesWarcastPolicy(const JsonNode & rules);
/// A Warcasting capture needs NEW_HORIZONS_WARCAST; older formats cannot hold it.
DLL_LINKAGE bool requiresWarcastFormat(const JsonNode & rules);
/// Strict captured {version:1} marker for the 34-Skill roster with Quartermaster
/// (new-horizons:quartermaster) and the Supply attribute. It requires the Warcasting marker.
DLL_LINKAGE bool usesQuartermasterPolicy(const JsonNode & rules);
/// A Quartermaster capture needs NEW_HORIZONS_QUARTERMASTER; older formats cannot hold it.
DLL_LINKAGE bool requiresQuartermasterFormat(const JsonNode & rules);
DLL_LINKAGE void validateQuartermasterFormat(const JsonNode & perks, const JsonNode & heroes, bool supported, bool saving);
/// Strict captured {version:1} marker: the Fortress Skill new-horizons:bulwarkOfTheMire is
/// Handling of Hazardous Beasts and Shroud of Nighon has Permanent Shadow. Captures without it
/// are converted on load (NewHorizonsHazardousBeastsMigration.h).
DLL_LINKAGE bool usesHazardousBeastsPolicy(const JsonNode & rules);
/// A Hazardous Beasts capture needs NEW_HORIZONS_HAZARDOUS_BEASTS; older formats cannot hold it.
DLL_LINKAGE bool requiresHazardousBeastsFormat(const JsonNode & rules);
/// Which roster and policy formats a stream can hold.
struct RosterFormatSupport
{
	bool sylvanAmbush = false;
	bool warcast = false;
	bool quartermaster = false;
	bool reinforcedMachines = false;
	bool hazardousBeasts = false;
	template<typename Handler> static RosterFormatSupport of(const Handler & h)
	{
		return {h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_AMBUSH), h.hasFeature(Handler::Version::NEW_HORIZONS_WARCAST),
			h.hasFeature(Handler::Version::NEW_HORIZONS_QUARTERMASTER), h.hasFeature(Handler::Version::NEW_HORIZONS_REINFORCED_MACHINES),
			h.hasFeature(Handler::Version::NEW_HORIZONS_HAZARDOUS_BEASTS)};
	}
};
/// The one save/load guard for those formats. Game settings pass the perk and hero
/// override envelopes; the captured rule pool passes each document as both.
DLL_LINKAGE void validateRosterPolicyFormats(const JsonNode & perks, const JsonNode & heroes,
	const RosterFormatSupport & supported, bool saving);
DLL_LINKAGE size_t canonicalSkillCount(const JsonNode & rules);
DLL_LINKAGE void validateSkillOfferWeightRow(const JsonNode & classWeights, const JsonNode & rules);
/// Absence preserves the historical automatic fifth-level policy.
DLL_LINKAGE std::optional<int> quickStudyRerollInterval(const JsonNode & rules);

/// Validate the complete generic registry.  Empty/null rules retain legacy
/// semantics and are accepted; an active registry must match the canonical
/// schema's cardinalities and preserve every scoped identity.
DLL_LINKAGE void validatePerkRules(const JsonNode & rules);
DLL_LINKAGE std::shared_ptr<const nativeRules::PreparedPilotPerks> preparePilotPerkRules(const JsonNode & rules);
/// Absent markers preserve historical skills; present policies are strict captured objects.
DLL_LINKAGE void validatePassiveFactionPolicies(const JsonNode & rules);
/// Only the explicit captured marker opts into weighted perk selection.
/// Old registries remain legacy; a present malformed marker is rejected.
DLL_LINKAGE bool usesWeightedPerkOffers(const JsonNode & rules);
/// Parent-first normalized weighting; progression is independently captured.
DLL_LINKAGE bool usesR2PerkOffers(const JsonNode & rules);
/// Absence preserves historical progression, including policy2 same-tier choices.
DLL_LINKAGE bool usesStrictPerkProgression(const JsonNode & rules);
/// Captured correction: Four Offer progression also permits exactly one perk per tier.
DLL_LINKAGE bool usesExclusivePerkTiers(const JsonNode & rules);
DLL_LINKAGE void validateWeightedPerkSerialization(const JsonNode & rules, bool supported, bool r2Supported = false,
	bool strictSupported = false, bool optionalRerollSupported = false, bool passiveFactionSupported = false);
/// Fresh-world paired admission only; historical resolved snapshots are not
/// retrofitted with a table or rejected for their intentionally absent marker.
DLL_LINKAGE void validateWeightedPerkCapture(const JsonNode & development, const JsonNode & perks);
DLL_LINKAGE bool crisisCommandProfileActive(const JsonNode & rules);

/// One-operation borrowed read view: construction ALWAYS validates the complete
/// captured catalogue. Keep that exact rules object alive and unchanged until
/// this view is destroyed; never retain it in hero state, a cache or a save.
/// Results own their values, while lookups parse only the requested perk row.
class DLL_LINKAGE ValidatedPerkRules
{
	friend class CompiledPerkCatalogue;
	const JsonNode & rules;
	bool active = false;
public:
	explicit ValidatedPerkRules(const JsonNode & captured);
	ValidatedPerkRules(const JsonNode & captured, std::shared_ptr<const nativeRules::PreparedPilotPerks> & prepared);
	ValidatedPerkRules(JsonNode &&) = delete;
	ValidatedPerkRules(const JsonNode &&) = delete;
	ValidatedPerkRules(const ValidatedPerkRules &) = delete;
	ValidatedPerkRules & operator=(const ValidatedPerkRules &) = delete;
	ValidatedPerkRules(ValidatedPerkRules &&) = delete;
	ValidatedPerkRules & operator=(ValidatedPerkRules &&) = delete;
	std::optional<PerkDefinition> definition(std::string_view skillId, std::string_view perkId) const;
	std::optional<SkillDefinition> skill(std::string_view skillId) const;
	/// Codec compatibility only: this sealed view already admitted the unchanged catalogue.
	void validateWeightedSerialization(bool supported, bool r2Supported = false,
		bool strictSupported = false, bool optionalRerollSupported = false, bool passiveFactionSupported = false) const;
};

/// Parse one saved skill from a validated registry.  The returned value owns
/// copies of all data and therefore remains stable if the source is changed.
/// Checks the complete registry at every call, which takes milliseconds: for the rules of a
/// hero ask PerkState::findSkill() and PerkState::findPerk() instead.
DLL_LINKAGE std::optional<SkillDefinition> perkSkill(const JsonNode & rules, std::string_view skillId);

/// Parse one saved perk from a validated registry.  Effects remain raw JSON;
/// no individual perk or effect literal is interpreted by this foundation.
DLL_LINKAGE std::optional<PerkDefinition> perkDefinition(const JsonNode & rules,
	std::string_view skillId, std::string_view perkId);

DLL_LINKAGE std::vector<PerkDefinition> perkOptions(const JsonNode & rules, std::string_view skillId);

/// Returns the minimum rank encoded by a generic registry prerequisite.
/// Unknown prerequisites are rejected by validatePerkRules().
DLL_LINKAGE int perkRequiredRank(std::string_view prerequisite);
}
