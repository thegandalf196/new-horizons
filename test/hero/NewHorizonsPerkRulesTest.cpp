/*
 * NewHorizonsPerkRulesTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../HistoricalFactionPerkRules.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/mapObjects/NewHorizonsNeutralCalibration.h"
#include "../../lib/json/JsonUtils.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/Limiters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/ObjectTemplate.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/serializer/CMemorySerializer.h"

#include <stdexcept>

namespace
{
JsonNode historicalOfferCodecRules()
{
	auto rules = historicalFactionPerkRules();
	// This fixture captures the original ordered R2 policy, before fixed
	// four-offer progression and revised Estates serialization requirements.
	for(const auto key : {"quickStudyPolicy", "connoisseurPolicy", "sylvanTacticsPolicy", "necromancyPolicy",
		"unifiedSkillProgressionVersion", "fourOfferProgressionVersion", "estatesPolicyVersion"})
		rules.Struct().erase(key);
	rules["perkProgressionPolicyVersion"].Integer() = 1;
	return rules;
}

void captureHistoricalMapDefaults(CMap & map)
{
	map.overrideGameSetting(EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT, JsonNode(100));
	map.overrideGameSetting(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT, JsonNode(100));
	map.overrideGameSetting(EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION,
		newHorizonsNeutralArmies::calibration::disabledSnapshot());
}
}

TEST(NewHorizonsPerkRules, CanonicalRegistryValidatesAndLookupOwnsItsData)
{
	using namespace newHorizonsHeroes;
	JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	ASSERT_TRUE(JsonUtils::validate(rules, "vcmi:newHorizonsPerks", "canonical perk rules"));
	ASSERT_NO_THROW(validatePerkRules(rules));
	const auto skill = perkSkill(rules, "new-horizons:offense");
	ASSERT_TRUE(skill);
	EXPECT_EQ(skill->perks.size(), PERK_CANONICAL_POOL_SIZE);
	const auto perk = perkDefinition(rules, skill->id, skill->perks.front().id);
	ASSERT_TRUE(perk);
	EXPECT_EQ(perkRequiredRank(perk->requiredRank), 1);
	rules["skills"].Struct().clear();
	EXPECT_EQ(perk->id, skill->perks.front().id);
}

TEST(NewHorizonsPerkRules, MixedSylvanCatalogKeepsTenStableTierSlotsAndExplicitPolicy)
{
	using namespace newHorizonsHeroes;
	JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	EXPECT_EQ(rules["sylvanTacticsPolicy"].Integer(), 6);
	const auto skill = perkSkill(rules, "new-horizons:sylvanLuck");
	ASSERT_TRUE(skill);
	EXPECT_EQ(skill->name, "Sylvan Tactics");
	ASSERT_EQ(skill->perks.size(), 10);
	const std::array<std::pair<const char *, const char *>, 10> expected = {{
		{"elvenPrecision", "Hunting Pack"}, {"forestSFavor", "Fleetfoot"},
		{"serendipity", "Patient Hunter"}, {"luckyRecovery", "Dappled Cover"},
		{"sharedFortune", "Evergreen Blessings"}, {"forestCover", "Forest Cover"},
		{"fortunateAim", "Disruptive Strike"}, {"startle", "Startle"},
		{"perfectMoment", "Perfect Moment"}, {"apexPredator", "Apex Predator"}
	}};
	for(size_t index = 0; index < expected.size(); ++index)
	{
		const auto & perk = skill->perks[index];
		EXPECT_EQ(perk.id, std::string("new-horizons:sylvanLuck.") + expected[index].first);
		EXPECT_EQ(perk.name, expected[index].second);
		EXPECT_EQ(perk.requiredRank, index < 4 ? "basic" : index < 8 ? "advanced" : "expert");
	}
	for(const int policy : {1, 2, 3, 4, 5, 6})
	{
		rules["sylvanTacticsPolicy"] = JsonNode(policy);
		EXPECT_TRUE(JsonUtils::validate(rules, "vcmi:newHorizonsPerks", "supported Sylvan policy"));
		EXPECT_NO_THROW(validatePerkRules(rules));
	}
	for(const int policy : {0, 7})
	{
		rules["sylvanTacticsPolicy"] = JsonNode(policy);
		EXPECT_FALSE(JsonUtils::validate(rules, "vcmi:newHorizonsPerks", "unknown Sylvan policy"));
		EXPECT_THROW(validatePerkRules(rules), std::runtime_error);
	}
	rules.Struct().erase("sylvanTacticsPolicy");
	EXPECT_TRUE(JsonUtils::validate(rules, "vcmi:newHorizonsPerks", "historical absent Sylvan policy"));
}

TEST(NewHorizonsPerkRules, OptionalDetailsOwnCapturedTextAndSurviveCurrentRoundtrip)
{
	using namespace newHorizonsHeroes;
	JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	auto & authored = rules["skills"]["new-horizons:offense"];
	authored.Struct().erase("details");
	authored["ranks"]["basic"].Struct().erase("details");
	authored["perks"].Vector().front().Struct().erase("details");
	const auto withoutDetails = perkSkill(rules, "new-horizons:offense");
	ASSERT_TRUE(withoutDetails);
	EXPECT_TRUE(withoutDetails->details.empty());
	EXPECT_TRUE(withoutDetails->rankDetails("basic").empty());
	EXPECT_TRUE(withoutDetails->perks.front().details.empty());

	authored["details"].String() = "Captured skill explanation.";
	authored["ranks"]["basic"]["details"].String() = "Captured Basic explanation.";
	authored["perks"].Vector().front()["details"].String() = "Captured perk explanation.";
	auto captured = perkSkill(rules, "new-horizons:offense");
	ASSERT_TRUE(captured);
	CMemorySerializer memory;
	captured->serialize(memory.oser);
	SkillDefinition restored;
	restored.serialize(memory.iser);
	EXPECT_EQ(restored, *captured);
	rules["skills"].Struct().clear();
	EXPECT_EQ(restored.details, "Captured skill explanation.");
	EXPECT_EQ(restored.rankDetails("basic"), "Captured Basic explanation.");
	EXPECT_EQ(restored.perks.front().details, "Captured perk explanation.");
}

TEST(NewHorizonsPerkRules, EmptyRegistryIsLegacyAndUnknownLookupStaysEmpty)
{
	using namespace newHorizonsHeroes;
	EXPECT_NO_THROW(validatePerkRules(JsonNode()));
	EXPECT_NO_THROW(validatePerkRules(JsonNode(JsonMap{})));
	EXPECT_FALSE(perkSkill(JsonNode(), "new-horizons:anything"));
	EXPECT_FALSE(perkDefinition(JsonNode(), "new-horizons:anything", "new-horizons:anything.perk"));
}

TEST(NewHorizonsPerkRules, VersionedCatalogAcceptsHistoricalAndCurrentButRejectsUnknownRevisions)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	EXPECT_EQ(rules["rulesetVersion"].Integer(), 2);
	for(const int version : {1, 2})
	{
		rules["rulesetVersion"].Integer() = version;
		EXPECT_NO_THROW(newHorizonsHeroes::validatePerkRules(rules));
		EXPECT_TRUE(JsonUtils::validate(rules, "vcmi:newHorizonsPerks", "supported perk catalog"));
	}
	for(const int version : {0, 3})
	{
		rules["rulesetVersion"].Integer() = version;
		EXPECT_THROW(newHorizonsHeroes::validatePerkRules(rules), std::runtime_error);
		EXPECT_FALSE(JsonUtils::validate(rules, "vcmi:newHorizonsPerks", "unknown perk catalog"));
	}
}

TEST(NewHorizonsPerkRules, RuntimeRejectsIdentityCardinalityRankAndEffectForgery)
{
	using namespace newHorizonsHeroes;
	const JsonNode original(JsonPath::builtin("config/newHorizonsPerks"));
	EXPECT_NO_THROW(validatePerkRules(original));
	std::vector<JsonNode> invalid(10, original);
	invalid[0]["skills"]["new-horizons:offense"]["id"].String() = "new-horizons:wrong";
	invalid[1]["skills"]["new-horizons:offense"]["perks"].Vector().pop_back();
	invalid[2]["skills"]["new-horizons:offense"]["perks"].Vector()[0]["requires"].String() = "master";
	invalid[3]["skills"]["new-horizons:offense"]["perks"].Vector()[0]["effect"]["status"].String() = "implemented";
	invalid[4]["skills"]["new-horizons:offense"]["perks"].Vector()[1]["id"] =
		invalid[4]["skills"]["new-horizons:offense"]["perks"].Vector()[0]["id"];
	invalid[5]["unexpected"].Bool() = true;
	invalid[6]["maxPerksPerSkill"].Integer() = 4;
	invalid[7]["skills"]["new-horizons:offense"]["perks"].Vector()[0]["id"].String() =
		"new-horizons:defense.borrowedPerk";
	invalid[8]["skills"]["new-horizons:offense"]["domain"].String() = "Anything";
	invalid[9]["skills"]["new-horizons:offense"]["availability"].String() = "Everyone sometimes";
	for(const auto & [key, invalidValue] : std::vector<std::pair<std::string, JsonNode>>{
		{"attackDamagePercent", JsonNode(1000001)}, {"maximumNegativeSpellRounds", JsonNode(1001)},
		{"retaliationsConsumed", JsonNode(1001)}, {"attackDamageReductionPercent", JsonNode(101)},
		{"beneficialDurationBonusRounds", JsonNode(1001)}, {"enemySpellCostBonus", JsonNode(1000001)},
		{"maxNegativeSpellRounds", JsonNode(1)}, {"attackDamagePercent", JsonNode(25.0)}})
	{
		auto forged = original;
		forged["skills"]["new-horizons:sylvanLuck"]["perks"].Vector().front()["effect"]["parameters"][key] = invalidValue;
		invalid.push_back(std::move(forged));
	}
	for(const auto & rules : invalid)
		EXPECT_THROW(validatePerkRules(rules), std::runtime_error);

	// Retired Crisis Command probes remain inert; active policy validation must
	// still reject corruption without changing the captured rules.
	const auto & unrelatedCorruption = invalid[1];
	const auto before = unrelatedCorruption;
	EXPECT_FALSE(crisisCommandProfileActive(unrelatedCorruption));
	EXPECT_NO_THROW(validateCrisisCommandProfileSerialization(unrelatedCorruption, true));
	EXPECT_THROW(validateWeightedPerkSerialization(unrelatedCorruption, true, true, true, true, true), std::runtime_error);
	EXPECT_EQ(unrelatedCorruption, before);
}

TEST(NewHorizonsPerkRules, SettingsSchemaAcceptsTheActualRegistry)
{
	JsonNode settings;
	settings["heroes"]["newHorizonsPerks"] = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
	EXPECT_TRUE(JsonUtils::validate(settings, "vcmi:gameSettings", "perk settings wrapper"));
}

TEST(NewHorizonsPerkRules, EveryCanonicalSkillResolvesToItsExactRegisteredEntity)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	for(const auto & [skillId, definition] : rules["skills"].Struct())
	{
		SCOPED_TRACE(skillId);
		const SecondarySkill decoded(SecondarySkill::decode(skillId));
		ASSERT_TRUE(decoded.hasValue());
		const auto * skill = LIBRARY->skills()->getById(decoded);
		ASSERT_NE(skill, nullptr);
		EXPECT_EQ(skill->getJsonKey(), skillId);
	}
}

TEST(NewHorizonsPerkRules, MissingOptionalSettingRemainsLegacyInsteadOfAsserting)
{
	GameSettings settings;
	EXPECT_TRUE(settings.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS).isNull());
}

TEST(NewHorizonsPerkRules, WeightedOfferPolicyIsExplicitAndAbsentCapturedRegistryRemainsLegacy)
{
	using namespace newHorizonsHeroes;
	const JsonNode current(JsonPath::builtin("config/newHorizonsPerks"));
	ASSERT_EQ(current["offerWeightPolicyVersion"].Integer(), PERK_OFFER_WEIGHT_POLICY_VERSION);
	EXPECT_TRUE(usesWeightedPerkOffers(current));
	EXPECT_TRUE(JsonUtils::validate(current, "vcmi:newHorizonsPerks", "weighted perk registry"));
	EXPECT_NO_THROW(validateWeightedPerkSerialization(current, true, true, true, true, true));
	EXPECT_THROW(validateWeightedPerkSerialization(current, false), std::runtime_error);

	auto capturedLegacy = historicalFactionPerkRules(current);
	capturedLegacy.Struct().erase("offerWeightPolicyVersion");
	capturedLegacy.Struct().erase("perkOfferNormalization");
	capturedLegacy.Struct().erase("perkProgressionPolicyVersion");
	capturedLegacy.Struct().erase("quickStudyPolicy");
	// The current fixed four-offer profile requires its ordered-tier prerequisite.
	ASSERT_TRUE(usesFourOfferProgression(capturedLegacy));
	EXPECT_THROW(validatePerkRules(capturedLegacy), std::runtime_error);
	capturedLegacy.Struct().erase("fourOfferProgressionVersion");
	capturedLegacy.Struct().erase("unifiedSkillProgressionVersion");
	capturedLegacy.Struct().erase("connoisseurPolicy");
	const auto before = capturedLegacy;
	EXPECT_NO_THROW(validatePerkRules(capturedLegacy));
	EXPECT_FALSE(usesWeightedPerkOffers(capturedLegacy));
	EXPECT_NO_THROW(validateWeightedPerkSerialization(capturedLegacy, false));
	EXPECT_TRUE(JsonUtils::validate(capturedLegacy, "vcmi:newHorizonsPerks", "captured legacy perk registry"));
	EXPECT_EQ(capturedLegacy, before);
	EXPECT_FALSE(capturedLegacy.Struct().contains("offerWeightPolicyVersion"));
	EXPECT_FALSE(usesWeightedPerkOffers(JsonNode()));
	EXPECT_FALSE(usesWeightedPerkOffers(JsonNode(JsonMap{})));
}

TEST(NewHorizonsPerkRules, WeightedOfferPolicyRejectsMalformedAndUnknownVersions)
{
	using namespace newHorizonsHeroes;
	const JsonNode current(JsonPath::builtin("config/newHorizonsPerks"));
	std::vector<JsonNode> invalid = {JsonNode(), JsonNode(false), JsonNode(0), JsonNode(-1),
		JsonNode(3), JsonNode(1.5), JsonNode("1"), JsonNode(JsonMap{})};
	JsonNode array;
	array.Vector().emplace_back(1);
	invalid.push_back(array);
	for(const auto & marker : invalid)
	{
		SCOPED_TRACE(marker.toString());
		auto rules = current;
		rules["offerWeightPolicyVersion"] = marker;
		const auto before = rules;
		EXPECT_THROW(validatePerkRules(rules), std::runtime_error);
		EXPECT_THROW(usesWeightedPerkOffers(rules), std::runtime_error);
		EXPECT_THROW(validateWeightedPerkSerialization(rules, true), std::runtime_error);
		EXPECT_THROW(validateWeightedPerkSerialization(rules, false), std::runtime_error);
		EXPECT_FALSE(JsonUtils::validate(rules, "vcmi:newHorizonsPerks", "malformed weighted perk marker"));
		EXPECT_EQ(rules, before);
	}
}

TEST(NewHorizonsPerkRules, CompatibilityRefusalsRetainMalformedStrictWeightedR2Order)
{
	using namespace newHorizonsHeroes;
	auto rules = historicalOfferCodecRules();
	// This control captures a pre-1153 policy; installed defaults cannot migrate it.
	rules.Struct().erase("quickStudyPolicy");
	ASSERT_TRUE(usesStrictPerkProgression(rules));
	const auto rejection = [&rules](bool supported, bool r2Supported, bool strictSupported) -> std::string
	{
		try
		{
			validateWeightedPerkSerialization(rules, supported, r2Supported, strictSupported);
			return {};
		}
		catch(const std::runtime_error & error)
		{
			return error.what();
		}
	};
	const auto before = rules;
	EXPECT_EQ(rejection(false, false, false), "Cannot serialize strict perk progression to an older format");
	EXPECT_EQ(rejection(false, false, true), "Cannot serialize weighted perk offers to an older format");
	EXPECT_EQ(rejection(true, false, true), "Cannot serialize R2 perk offers to an older format");
	EXPECT_EQ(rejection(true, true, true), "");
	EXPECT_EQ(rules, before);

	rules["skills"]["new-horizons:offense"]["perks"].Vector().pop_back();
	EXPECT_TRUE(rejection(false, false, false).starts_with("Invalid New Horizons perk rules: "));
}

TEST(NewHorizonsPerkRules, GlobalSettingsRefusesPriorCodecAndCurrentCodecPreservesWeightedPolicyWithoutHeroes)
{
	auto current = historicalOfferCodecRules();
	// Retain this exact historical policy1/1113 boundary control.
	current["offerWeightPolicyVersion"].Integer() = 1;
	current.Struct().erase("perkOfferNormalization");
	current.Struct().erase("perkProgressionPolicyVersion");
	current.setOverrideFlag(true);
	JsonNode noDevelopment(JsonMap{});
	noDevelopment.setOverrideFlag(true);
	ASSERT_TRUE(newHorizonsHeroes::usesWeightedPerkOffers(current));
	auto legacy = current;
	legacy.Struct().erase("offerWeightPolicyVersion");
	GameSettings source;
	source.addOverride(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	source.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, current);
	ASSERT_FALSE(newHorizonsHeroes::usesRules(source.getValue(EGameSettings::HEROES_NEW_HORIZONS)));
	CMemorySerializer oldWrite;
	oldWrite.oser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	EXPECT_THROW(source.serialize(oldWrite.oser), std::runtime_error);
	EXPECT_TRUE(oldWrite.extractBuffer().empty()); // preflight, before any override bytes.

	CMemorySerializer currentWire;
	currentWire.oser.version = ESerializationVersion::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES;
	currentWire.iser.version = ESerializationVersion::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES;
	EXPECT_THROW(source.serialize(currentWire.oser), std::runtime_error);
	EXPECT_TRUE(currentWire.extractBuffer().empty());
	currentWire.oser.version = currentWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(source.serialize(currentWire.oser));
	GameSettings decoded;
	ASSERT_NO_THROW(decoded.serialize(currentWire.iser));
	EXPECT_EQ(decoded.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), current);
	EXPECT_FALSE(newHorizonsHeroes::usesRules(decoded.getValue(EGameSettings::HEROES_NEW_HORIZONS)));

	// JsonNode's raw codec remains readable; actual GameSettings admission
	// rejects that known newer policy before replacing existing overrides.
	JsonNode raw;
	raw["heroes"]["newHorizons"] = noDevelopment;
	raw["heroes"]["newHorizonsPerks"] = current;
	CMemorySerializer oldRead;
	oldRead.oser & raw;
	oldRead.iser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	GameSettings unchanged;
	unchanged.addOverride(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	unchanged.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, legacy);
	const auto before = unchanged.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS);
	EXPECT_THROW(unchanged.serialize(oldRead.iser), std::runtime_error);
	EXPECT_EQ(unchanged.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), before);
	EXPECT_FALSE(newHorizonsHeroes::usesWeightedPerkOffers(before));

	GameSettings oldSource;
	oldSource.addOverride(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	oldSource.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, legacy);
	CMemorySerializer legacyWire;
	legacyWire.oser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	legacyWire.iser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	EXPECT_THROW(oldSource.serialize(legacyWire.oser), std::runtime_error);
	EXPECT_TRUE(legacyWire.extractBuffer().empty());
	legacyWire.oser.version = legacyWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(oldSource.serialize(legacyWire.oser));
	GameSettings oldDecoded;
	ASSERT_NO_THROW(oldDecoded.serialize(legacyWire.iser));
	EXPECT_EQ(oldDecoded.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), legacy);
	EXPECT_FALSE(oldDecoded.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS).Struct().contains("offerWeightPolicyVersion"));
}

TEST(NewHorizonsPerkRules, EmptyMapRefusesPriorCodecAndCurrentCodecPreservesGlobalWeightedPolicy)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto current = historicalOfferCodecRules();
	// Retain this exact historical policy1/1113 boundary control.
	current["offerWeightPolicyVersion"].Integer() = 1;
	current.Struct().erase("perkOfferNormalization");
	current.Struct().erase("perkProgressionPolicyVersion");
	current.setOverrideFlag(true);
	auto legacy = current;
	legacy.Struct().erase("offerWeightPolicyVersion");
	JsonNode noDevelopment(JsonMap{});
	noDevelopment.setOverrideFlag(true);
	CMap source(nullptr);
	captureHistoricalMapDefaults(source);
	source.width = source.height = 1;
	source.mapLayers = {MapLayerId::SURFACE};
	source.initTerrain();
	source.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	source.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, current);
	ASSERT_TRUE(source.objects.empty());
	ASSERT_TRUE(source.getHeroesOnMap().empty());
	ASSERT_TRUE(source.getHeroesInPool().empty());
	ASSERT_FALSE(newHorizonsHeroes::usesRules(source.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS)));
	CMemorySerializer oldWrite;
	oldWrite.oser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	EXPECT_THROW(source.serialize(oldWrite.oser), std::runtime_error);
	EXPECT_TRUE(oldWrite.extractBuffer().empty()); // outer map guard, before its header.

	CMemorySerializer currentWire;
	currentWire.oser.version = ESerializationVersion::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES;
	currentWire.iser.version = ESerializationVersion::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES;
	EXPECT_THROW(source.serialize(currentWire.oser), std::runtime_error);
	EXPECT_TRUE(currentWire.extractBuffer().empty());
	currentWire.oser.version = currentWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(source.serialize(currentWire.oser));
	const auto bytes = currentWire.extractBuffer();
	CMemorySerializer currentRead(bytes);
	currentRead.iser.version = ESerializationVersion::CURRENT;
	CMap decoded(nullptr);
	ASSERT_NO_THROW(decoded.serialize(currentRead.iser));
	EXPECT_TRUE(decoded.objects.empty());
	EXPECT_TRUE(decoded.getHeroesOnMap().empty());
	EXPECT_TRUE(decoded.getHeroesInPool().empty());
	EXPECT_EQ(decoded.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), current);
	EXPECT_FALSE(newHorizonsHeroes::usesRules(decoded.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS)));

	CMemorySerializer olderRead(bytes);
	olderRead.iser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	CMap refused(nullptr);
	refused.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	refused.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, legacy);
	EXPECT_THROW(refused.serialize(olderRead.iser), std::runtime_error);
	// The map header has already been decoded; only override installation is
	// asserted atomic here, not a transactional whole-map decoder guarantee.
	EXPECT_EQ(refused.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), legacy);

	source.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, legacy);
	CMemorySerializer legacyWire;
	legacyWire.oser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	legacyWire.iser.version = ESerializationVersion::NEW_HORIZONS_HERO_LUCK;
	EXPECT_THROW(source.serialize(legacyWire.oser), std::runtime_error);
	EXPECT_TRUE(legacyWire.extractBuffer().empty());
	legacyWire.oser.version = legacyWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(source.serialize(legacyWire.oser));
	CMap oldDecoded(nullptr);
	ASSERT_NO_THROW(oldDecoded.serialize(legacyWire.iser));
	EXPECT_EQ(oldDecoded.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), legacy);
	EXPECT_FALSE(newHorizonsHeroes::usesWeightedPerkOffers(oldDecoded.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS)));
}

TEST(NewHorizonsPerkRules, R2NormalizationRequiresFiniteRatioAtLeastOneAndExactMathVersion)
{
	const JsonNode baseline(JsonPath::builtin("config/newHorizonsPerks"));
	ASSERT_TRUE(newHorizonsHeroes::usesR2PerkOffers(baseline));
	ASSERT_NO_THROW(newHorizonsHeroes::validatePerkRules(baseline));
	ASSERT_TRUE(JsonUtils::validate(baseline, "vcmi:newHorizonsPerks", "R2 baseline"));
	for(const auto & invalid : {JsonNode(), JsonNode(false), JsonNode("2"), JsonNode(0.0), JsonNode(0.5)})
	{
		SCOPED_TRACE(invalid.toCompactString());
		auto bad = baseline;
		bad["perkOfferNormalization"]["maximumPreferenceRatio"] = invalid;
		EXPECT_THROW(newHorizonsHeroes::validatePerkRules(bad), std::runtime_error);
		EXPECT_FALSE(JsonUtils::validate(bad, "vcmi:newHorizonsPerks", "R2 malformed ratio"));
	}
	auto bad = baseline;
	bad["perkOfferNormalization"] = JsonNode();
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(bad), std::runtime_error);
	EXPECT_FALSE(JsonUtils::validate(bad, "vcmi:newHorizonsPerks", "R2 null normalization"));
	bad = baseline;
	bad["perkOfferNormalization"]["mathVersion"].Integer() = 2;
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(bad), std::runtime_error);
	for(double ratio : {1.0, 1.5, 2.0, 3.0})
	{
		auto valid = baseline;
		valid["perkOfferNormalization"]["maximumPreferenceRatio"].Float() = ratio;
		EXPECT_NO_THROW(newHorizonsHeroes::validatePerkRules(valid));
	}
}

TEST(NewHorizonsPerkRules, R2GlobalOnlyCodecRejectsPreviousEpochAndCurrentCodecPreservesOfferPolicyAbsence)
{
	auto current = historicalOfferCodecRules();
	current.Struct().erase("perkProgressionPolicyVersion"); // Explicit historical R2 codec.
	current.setOverrideFlag(true);
	GameSettings settings;
	settings.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, current);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_MASTER_SPELLWARD;
	EXPECT_THROW(settings.serialize(old.oser), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	CMemorySerializer wire;
	ASSERT_NO_THROW(settings.serialize(wire.oser));
	GameSettings decoded;
	ASSERT_NO_THROW(decoded.serialize(wire.iser));
	EXPECT_EQ(decoded.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), current);
	auto legacy = current;
	legacy.Struct().erase("offerWeightPolicyVersion");
	legacy.Struct().erase("perkOfferNormalization");
	legacy.Struct().erase("perkProgressionPolicyVersion");
	GameSettings oldSettings;
	oldSettings.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, legacy);
	CMemorySerializer oldWire;
	oldWire.oser.version = ESerializationVersion::NEW_HORIZONS_MASTER_SPELLWARD;
	EXPECT_THROW(oldSettings.serialize(oldWire.oser), std::runtime_error);
	EXPECT_TRUE(oldWire.extractBuffer().empty());
	oldWire.oser.version = oldWire.iser.version = ESerializationVersion::CURRENT;
	EXPECT_NO_THROW(oldSettings.serialize(oldWire.oser));
}

TEST(NewHorizonsPerkRules, R2RawPreviousSettingsReaderRejectsBeforeReplacingPolicyOne)
{
	auto current = historicalOfferCodecRules();
	current.Struct().erase("perkProgressionPolicyVersion"); // Explicit historical R2 codec.
	ASSERT_EQ(current["offerWeightPolicyVersion"].Integer(), 2);
	current.setOverrideFlag(true);
	auto policyOne = current;
	policyOne["offerWeightPolicyVersion"].Integer() = 1;
	policyOne.Struct().erase("perkOfferNormalization");
	policyOne.Struct().erase("perkProgressionPolicyVersion");
	JsonNode noDevelopment(JsonMap{});
	noDevelopment.setOverrideFlag(true);
	GameSettings target;
	target.addOverride(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	target.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, policyOne);
	// Successful binary loads deliberately capture these historical defaults.
	// Make them explicit so full-byte equality also checks the policy-one round trip.
	JsonNode finalLuck(false);
	JsonNode moraleDamage(100);
	target.addOverride(EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK, finalLuck);
	target.addOverride(EGameSettings::COMBAT_MORALE_EXTRA_DAMAGE_PERCENT, moraleDamage);
	target.addOverride(EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT, JsonNode(100));
	target.addOverride(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT, JsonNode(100));
	target.addOverride(EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION,
		newHorizonsNeutralArmies::calibration::disabledSnapshot());
	target.addOverride(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
	target.addOverride(EGameSettings::TOWNS_GOVERNORS, JsonNode(false));
	target.addOverride(EGameSettings::TOWNS_GOVERNOR_RULES, JsonNode(JsonMap{}));
	target.addOverride(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
	target.addOverride(EGameSettings::TOWNS_SPECIALIZATIONS, JsonNode(JsonMap{}));
	const auto snapshot = [](GameSettings & settings)
	{
		CMemorySerializer memory;
		settings.serialize(memory.oser);
		return memory.extractBuffer();
	};
	const auto before = snapshot(target);

	// Forge only the raw settings payload; the normal writer refuses R2.
	JsonNode raw;
	raw["heroes"]["newHorizons"] = noDevelopment;
	raw["heroes"]["newHorizonsPerks"] = current;
	CMemorySerializer forged;
	forged.oser.version = ESerializationVersion::NEW_HORIZONS_MASTER_SPELLWARD;
	forged.iser.version = forged.oser.version;
	forged.oser & raw;
	EXPECT_THROW(target.serialize(forged.iser), std::runtime_error);
	EXPECT_EQ(snapshot(target), before);

	CMemorySerializer previous;
	previous.oser.version = ESerializationVersion::NEW_HORIZONS_MASTER_SPELLWARD;
	previous.iser.version = previous.oser.version;
	EXPECT_THROW(target.serialize(previous.oser), std::runtime_error);
	EXPECT_TRUE(previous.extractBuffer().empty());
	previous.oser.version = previous.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(target.serialize(previous.oser));
	GameSettings restored;
	ASSERT_NO_THROW(restored.serialize(previous.iser));
	EXPECT_EQ(snapshot(restored), before);
	EXPECT_EQ(restored.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), policyOne);
}

TEST(NewHorizonsPerkRules, R2EmptyMapCodecGuardsPreviousEpochAndCurrentCodecRetainsPolicyOne)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto current = historicalOfferCodecRules();
	current.Struct().erase("perkProgressionPolicyVersion"); // Explicit historical R2 codec.
	ASSERT_EQ(current["offerWeightPolicyVersion"].Integer(), 2);
	current.setOverrideFlag(true);
	auto policyOne = current;
	policyOne["offerWeightPolicyVersion"].Integer() = 1;
	policyOne.Struct().erase("perkOfferNormalization");
	policyOne.Struct().erase("perkProgressionPolicyVersion");
	JsonNode noDevelopment(JsonMap{});
	noDevelopment.setOverrideFlag(true);
	CMap source(nullptr);
	captureHistoricalMapDefaults(source);
	source.width = source.height = 1;
	source.mapLayers = {MapLayerId::SURFACE};
	source.initTerrain();
	source.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	source.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, current);
	ASSERT_TRUE(source.objects.empty());
	ASSERT_TRUE(source.getHeroesOnMap().empty());
	ASSERT_TRUE(source.getHeroesInPool().empty());
	ASSERT_FALSE(newHorizonsHeroes::usesRules(
		source.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS)));
	CMemorySerializer previousWrite;
	previousWrite.oser.version = ESerializationVersion::NEW_HORIZONS_MASTER_SPELLWARD;
	EXPECT_THROW(source.serialize(previousWrite.oser), std::runtime_error);
	EXPECT_TRUE(previousWrite.extractBuffer().empty());

	CMemorySerializer currentWire;
	ASSERT_NO_THROW(source.serialize(currentWire.oser));
	const auto bytes = currentWire.extractBuffer();
	CMemorySerializer currentRead(bytes);
	CMap decoded(nullptr);
	ASSERT_NO_THROW(decoded.serialize(currentRead.iser));
	EXPECT_EQ(decoded.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), current);
	EXPECT_TRUE(decoded.objects.empty());
	EXPECT_TRUE(decoded.getHeroesOnMap().empty());
	EXPECT_TRUE(decoded.getHeroesInPool().empty());
	CMemorySerializer previousRead(bytes);
	previousRead.iser.version = ESerializationVersion::NEW_HORIZONS_MASTER_SPELLWARD;
	CMap refused(nullptr);
	refused.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, noDevelopment);
	refused.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, policyOne);
	EXPECT_THROW(refused.serialize(previousRead.iser), std::runtime_error);
	// Only override installation is atomic; the map header may be decoded.
	EXPECT_EQ(refused.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), policyOne);

	source.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, policyOne);
	CMemorySerializer policyOneWire;
	policyOneWire.oser.version = ESerializationVersion::NEW_HORIZONS_MASTER_SPELLWARD;
	policyOneWire.iser.version = policyOneWire.oser.version;
	EXPECT_THROW(source.serialize(policyOneWire.oser), std::runtime_error);
	EXPECT_TRUE(policyOneWire.extractBuffer().empty());
	policyOneWire.oser.version = policyOneWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(source.serialize(policyOneWire.oser));
	CMap oldDecoded(nullptr);
	ASSERT_NO_THROW(oldDecoded.serialize(policyOneWire.iser));
	EXPECT_EQ(oldDecoded.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), policyOne);
}

TEST(NewHorizonsPerkRules, StrictProgressionMarkerIsOrthogonalExactAndHistoricalAbsenceIsPreserved)
{
	const JsonNode current(JsonPath::builtin("config/newHorizonsPerks"));
	ASSERT_EQ(current["offerWeightPolicyVersion"].Integer(), 2);
	ASSERT_EQ(current["perkProgressionPolicyVersion"].Integer(), 2);
	ASSERT_TRUE(newHorizonsHeroes::usesStrictPerkProgression(current));
	EXPECT_TRUE(newHorizonsHeroes::usesR2PerkOffers(current));
	ASSERT_TRUE(newHorizonsHeroes::usesFourOfferProgression(current));
	auto missingCurrentPrerequisite = current;
	missingCurrentPrerequisite.Struct().erase("perkProgressionPolicyVersion");
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(missingCurrentPrerequisite), std::runtime_error);
	auto historical = historicalOfferCodecRules();
	ASSERT_FALSE(newHorizonsHeroes::usesFourOfferProgression(historical));
	ASSERT_EQ(historical["perkProgressionPolicyVersion"].Integer(), 1);
	historical.Struct().erase("perkProgressionPolicyVersion");
	const auto before = historical;
	EXPECT_FALSE(newHorizonsHeroes::usesStrictPerkProgression(historical));
	EXPECT_TRUE(newHorizonsHeroes::usesR2PerkOffers(historical));
	EXPECT_NO_THROW(newHorizonsHeroes::validateWeightedPerkSerialization(historical, true, true));
	EXPECT_EQ(historical, before);
	for(const auto & marker : {JsonNode(), JsonNode(false), JsonNode(0), JsonNode(3), JsonNode(1.0), JsonNode(1.5), JsonNode("1")})
	{
		auto invalid = current;
		invalid["perkProgressionPolicyVersion"] = marker;
		EXPECT_THROW(newHorizonsHeroes::validatePerkRules(invalid), std::runtime_error);
		EXPECT_FALSE(JsonUtils::validate(invalid, "vcmi:newHorizonsPerks", "invalid strict progression marker"));
	}
	auto mismatched = current;
	mismatched["offerWeightPolicyVersion"].Integer() = 1;
	mismatched.Struct().erase("perkOfferNormalization");
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(mismatched), std::runtime_error);
}

TEST(NewHorizonsPerkRules, StrictSettings1117FenceRejectsBeforeWriteAndBeforeOverrideReplacement)
{
	auto current = historicalOfferCodecRules();
	ASSERT_TRUE(newHorizonsHeroes::usesStrictPerkProgression(current));
	current.setOverrideFlag(true);
	auto historical = current;
	historical.Struct().erase("perkProgressionPolicyVersion");
	GameSettings source;
	source.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, current);
	CMemorySerializer refused;
	refused.oser.version = ESerializationVersion::NEW_HORIZONS_R2_PERK_OFFERS;
	EXPECT_THROW(source.serialize(refused.oser), std::runtime_error);
	EXPECT_TRUE(refused.extractBuffer().empty());
	GameSettings target;
	target.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, historical);
	const auto bytes = [](GameSettings & value)
	{
		CMemorySerializer wire;
		value.serialize(wire.oser);
		return wire.extractBuffer();
	};
	const auto before = bytes(target);
	JsonNode raw;
	raw["heroes"]["newHorizonsPerks"] = current;
	CMemorySerializer forged;
	forged.oser.version = forged.iser.version = ESerializationVersion::NEW_HORIZONS_R2_PERK_OFFERS;
	forged.oser & raw; // Deliberately bypass ONLY the writer for this malformed input.
	EXPECT_THROW(target.serialize(forged.iser), std::runtime_error);
	EXPECT_EQ(bytes(target), before);
	CMemorySerializer oldWire;
	oldWire.oser.version = oldWire.iser.version = ESerializationVersion::NEW_HORIZONS_R2_PERK_OFFERS;
	EXPECT_THROW(target.serialize(oldWire.oser), std::runtime_error);
	EXPECT_TRUE(oldWire.extractBuffer().empty());
	oldWire.oser.version = oldWire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(target.serialize(oldWire.oser));
	GameSettings restored;
	ASSERT_NO_THROW(restored.serialize(oldWire.iser));
	EXPECT_EQ(restored.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), historical);
	CMemorySerializer currentWire;
	ASSERT_NO_THROW(source.serialize(currentWire.oser));
	GameSettings currentRead;
	ASSERT_NO_THROW(currentRead.serialize(currentWire.iser));
	EXPECT_EQ(currentRead.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), current);
}

TEST(NewHorizonsPerkRules, StrictEmptyMap1117WriterRefusesBeforeHeaderAndCurrentCodecPreservesMarker)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto current = historicalOfferCodecRules();
	current.setOverrideFlag(true);
	CMap source(nullptr);
	captureHistoricalMapDefaults(source);
	source.width = source.height = 1;
	source.mapLayers = {MapLayerId::SURFACE};
	source.initTerrain();
	source.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, current);
	ASSERT_TRUE(source.objects.empty());
	CMemorySerializer refused;
	refused.oser.version = ESerializationVersion::NEW_HORIZONS_R2_PERK_OFFERS;
	EXPECT_THROW(source.serialize(refused.oser), std::runtime_error);
	EXPECT_TRUE(refused.extractBuffer().empty());
	CMemorySerializer wire;
	ASSERT_NO_THROW(source.serialize(wire.oser));
	CMap decoded(nullptr);
	ASSERT_NO_THROW(decoded.serialize(wire.iser));
	EXPECT_EQ(decoded.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), current);
	EXPECT_TRUE(decoded.objects.empty());
}

TEST(NewHorizonsPerkRules, ConnoisseurRerollRequiresItsOwnCapabilityAndPreservesCapturedAbsence)
{
	using namespace newHorizonsHeroes;
	auto current = historicalOfferCodecRules();
	current["connoisseurPolicy"]["version"].Integer() = 1;
	const auto before = current;
	EXPECT_EQ(quickStudyRerollInterval(current), 1);
	EXPECT_NO_THROW(validateWeightedPerkSerialization(current, true, true, true, true));
	EXPECT_THROW(validateWeightedPerkSerialization(current, true, true, true, false), std::runtime_error);
	EXPECT_EQ(current, before);
	auto historical = current;
	historical.Struct().erase("connoisseurPolicy");
	EXPECT_FALSE(quickStudyRerollInterval(historical));
	EXPECT_NO_THROW(validateWeightedPerkSerialization(historical, true, true, true, false));

	GameSettings settings;
	settings.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, current);
	CMemorySerializer unsupported;
	unsupported.oser.version = ESerializationVersion::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES;
	EXPECT_THROW(settings.serialize(unsupported.oser), std::runtime_error);
	EXPECT_TRUE(unsupported.extractBuffer().empty());
	CMemorySerializer supported;
	supported.oser.version = supported.iser.version = ESerializationVersion::NEW_HORIZONS_OPTIONAL_QUICK_STUDY;
	EXPECT_THROW(settings.serialize(supported.oser), std::runtime_error);
	EXPECT_TRUE(supported.extractBuffer().empty());
	supported.oser.version = supported.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(settings.serialize(supported.oser));
	GameSettings restored;
	ASSERT_NO_THROW(restored.serialize(supported.iser));
	EXPECT_EQ(restored.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), current);
}

TEST(NewHorizonsPerkRules, BloodrageRevisionIsOptionalStrictAndCaptured)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	ASSERT_EQ(rules["bloodragePolicy"]["version"].Integer(), 2);
	EXPECT_NO_THROW(newHorizonsHeroes::validatePerkRules(rules));
	CMemorySerializer serializer;
	serializer.oser & rules;
	JsonNode restored;
	serializer.iser & restored;
	EXPECT_EQ(restored, rules);
	rules["bloodragePolicy"]["version"].Integer() = 1;
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(rules), std::runtime_error);
	rules["bloodragePolicy"]["version"].Float() = 2.0;
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(rules), std::runtime_error);
	rules.Struct().erase("bloodragePolicy");
	EXPECT_NO_THROW(newHorizonsHeroes::validatePerkRules(rules));
}
