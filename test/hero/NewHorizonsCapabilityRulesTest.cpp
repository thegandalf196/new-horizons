/*
 * NewHorizonsCapabilityRulesTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "HistoricalCapabilityRules.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/hero/NewHorizonsFactionEquipmentShop.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/entities/hero/SiegeCapabilityRead.h"
#include "../../lib/json/JsonUtils.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/ESerializationVersion.h"

#include <limits>
#include <stdexcept>

namespace
{
JsonNode resolvedCapabilities()
{
	JsonNode result;
	result["schemaVersion"].Integer() = 1;
	result["rulesetVersion"].Integer() = 1;
	result["profile"]["base"].Integer() = 2000;
	result["profile"]["perLevel"].Integer() = 200;
	for(int value : {0, 10, 20, 30})
		result["leadership"]["skillBonusPercent"].Vector().emplace_back(value);
	result["leadership"]["minimumMovementPercent"].Integer() = 50;
	for(int value : {1, 2, 3, 4})
		result["siege"]["ballistaDamageMultiplier"].Vector().emplace_back(value);
	return result;
}
}

TEST(NewHorizonsCapabilityRules, HistoricalV4HasFullDeclaredMightAndMagicProfiles)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = historicalCapabilityRulesV4();
	ASSERT_TRUE(JsonUtils::validate(rules, "vcmi:newHorizonsCapabilities", "canonical capability data"));
	ASSERT_NO_THROW(newHorizonsHeroes::validateCapabilityRules(rules, true));
	EXPECT_EQ(rules["rulesetVersion"].Integer(), 4);
	ASSERT_EQ(rules["classProfiles"].Struct().size(), 18u);
	struct ExpectedProfile
	{
		const char * name;
		int base;
		int perLevel;
	};
	const std::array<ExpectedProfile, 18> profiles{{
		{"barbarian", 1100, 60}, {"beastmaster", 1100, 60},
		{"knight", 1025, 55}, {"demoniac", 1025, 55}, {"overlord", 1025, 55},
		{"ranger", 950, 50}, {"deathknight", 950, 50},
		{"alchemist", 875, 45}, {"battlemage", 875, 45}, {"planeswalker", 875, 45},
		{"cleric", 725, 35}, {"heretic", 725, 35}, {"necromancer", 725, 35},
		{"warlock", 725, 35}, {"witch", 725, 35},
		{"druid", 650, 30}, {"wizard", 650, 30}, {"elementalist", 650, 30}}};
	for(const auto & expected : profiles)
	{
		SCOPED_TRACE(expected.name);
		const auto saved = newHorizonsHeroes::resolveCapabilityRules(rules,
			HeroClassID(HeroClassID::decode(std::string("core:") + expected.name)));
		EXPECT_EQ(saved["profile"]["base"].Integer(), expected.base);
		EXPECT_EQ(saved["profile"]["perLevel"].Integer(), expected.perLevel);
		EXPECT_EQ(newHorizonsHeroes::capabilityLeadershipRating(saved, 4),
			expected.base + 3 * expected.perLevel);
		EXPECT_EQ(newHorizonsHeroes::capabilityLeadershipPerLevel(saved), expected.perLevel);
	}
	const auto knight = newHorizonsHeroes::resolveCapabilityRules(rules,
		HeroClassID(HeroClassID::decode("core:knight")));
	EXPECT_EQ(newHorizonsHeroes::capabilityLeadershipRating(knight, 2), 1080);
	for(int rank = 0; rank < 4; ++rank)
		EXPECT_EQ(newHorizonsHeroes::capabilityBallistaMultiplier(knight, rank), rank + 1);
}

TEST(NewHorizonsCapabilityRules, SkeletonTransformerRequiresExplicitSavedMarkerAndPreservesIt)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode rules(JsonPath::builtin("config/newHorizonsCapabilities"));
	EXPECT_EQ(newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(rules), 50);
	const auto resolved = newHorizonsHeroes::resolveCapabilityRules(rules,
		HeroClassID(HeroClassID::decode("core:necromancer")));
	EXPECT_EQ(newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(resolved), 50);
	CMemorySerializer serializer;
	serializer.oser & resolved;
	JsonNode restored;
	serializer.iser & restored;
	EXPECT_EQ(newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(restored), 50);
	auto historical = rules;
	historical.Struct().erase("skeletonTransformer");
	EXPECT_FALSE(newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(historical));
	EXPECT_FALSE(newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(JsonNode()));
	for(double value : {0.0, 101.0, 50.5})
	{
		auto invalid = rules;
		invalid["skeletonTransformer"]["aggregateHealthPercent"].Float() = value;
		EXPECT_THROW(newHorizonsHeroes::validateCapabilityRules(invalid, false), std::runtime_error);
	}
}

TEST(NewHorizonsCapabilityRules, CanonicalLeadershipUsesIndependentPerSlotLimits)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = historicalCapabilityRulesV4();
	const auto knight = newHorizonsHeroes::resolveCapabilityRules(rules,
		HeroClassID(HeroClassID::decode("core:knight")));
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID halberdier(CreatureID::decode("core:halberdier"));
	EXPECT_EQ(newHorizonsHeroes::capabilityCreatureLeadershipRequirement(knight, pikeman), 60);
	EXPECT_EQ(newHorizonsHeroes::capabilityCreatureLeadershipRequirement(knight, halberdier), 60);

	const auto pikemanSlot = newHorizonsHeroes::capabilityLeadershipSlot(knight, 1, pikeman);
	const auto halberdierSlot = newHorizonsHeroes::capabilityLeadershipSlot(knight, 1, halberdier);
	ASSERT_TRUE(pikemanSlot);
	ASSERT_TRUE(halberdierSlot);
	EXPECT_EQ(pikemanSlot->leadership, 1025);
	EXPECT_EQ(pikemanSlot->maximum, 17);
	EXPECT_TRUE(pikemanSlot->accepts(17));
	EXPECT_FALSE(pikemanSlot->accepts(18));
	EXPECT_EQ(halberdierSlot->maximum, 17);
	// A second slot is evaluated from the full hero rating again; there is no shared budget.
	EXPECT_EQ(newHorizonsHeroes::capabilityLeadershipSlot(knight, 1, pikeman)->maximum, 17);
}

TEST(NewHorizonsCapabilityRules, EveryLoadedUpgradePreservesRequirementUsageAndPerSlotCapacity)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = historicalCapabilityRulesV4();
	const auto resolved = newHorizonsHeroes::resolveCapabilityRules(rules,
		HeroClassID(HeroClassID::decode("core:knight")));
	size_t edges = 0;
	for(const auto & base : LIBRARY->creh->objects)
	{
		if(!base)
			continue;
		for(const auto upgrade : base->upgrades)
		{
			ASSERT_NE(upgrade.toCreature(), nullptr);
			SCOPED_TRACE(base->getJsonKey() + " -> " + upgrade.toCreature()->getJsonKey());
			const auto before = newHorizonsHeroes::capabilityLeadershipSlot(resolved, 20, base->getId());
			const auto after = newHorizonsHeroes::capabilityLeadershipSlot(resolved, 20, upgrade);
			if(!before)
			{
				// New creature lines must not acquire requirements in frozen rules.
				EXPECT_FALSE(after);
				continue;
			}
			ASSERT_TRUE(after);
			EXPECT_GT(before->requirement, 0);
			EXPECT_EQ(after->requirement, before->requirement);
			EXPECT_EQ(after->maximum, before->maximum);
			for(const int count : {1, 7, 100})
				EXPECT_EQ(int64_t(count) * after->requirement, int64_t(count) * before->requirement);
			++edges;
		}
	}
	// 65 since the Faerie extends the existing Pixie line (Sprite -> Faerie) and inherits its requirement.
	EXPECT_EQ(edges, 65u);
}

TEST(NewHorizonsCapabilityRules, MummyUpgradeUsesCurrentRequirementsWithoutReinterpretingHistoricalRules)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const CreatureID mummy(CreatureID::decode("core:mummy"));
	const CreatureID royal(CreatureID::decode("new-horizons:royalMummy"));
	ASSERT_TRUE(mummy.hasValue());
	ASSERT_TRUE(royal.hasValue());
	const auto knight = HeroClassID(HeroClassID::decode("core:knight"));
	const auto historical = newHorizonsHeroes::resolveCapabilityRules(historicalCapabilityRulesV4(), knight);
	for(const auto creature : {mummy, royal})
	{
		EXPECT_EQ(newHorizonsHeroes::capabilityCreatureLeadershipRequirement(historical, creature), 0);
		EXPECT_FALSE(newHorizonsHeroes::capabilityLeadershipSlot(historical, 20, creature));
	}
	const JsonNode current(JsonPath::builtin("config/newHorizonsCapabilities"));
	const auto captured = newHorizonsHeroes::resolveCapabilityRules(current, knight);
	CMemorySerializer serializer;
	serializer.oser & captured;
	JsonNode restored;
	serializer.iser & restored;
	EXPECT_EQ(restored, captured);
	EXPECT_NO_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(restored));
	for(const auto creature : {mummy, royal})
		EXPECT_EQ(newHorizonsHeroes::capabilityCreatureLeadershipRequirement(restored, creature), 50);
}

TEST(NewHorizonsCapabilityRules, HistoricalUpgradeMultiplierAndExplicitOverridesSurviveRoundTrip)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto historical = historicalCapabilityRulesV4();
	historical["leadership"]["upgradeMultiplierPercent"].Integer() = 120;
	historical["leadership"]["upgradeRounding"].Integer() = 10;
	historical["leadership"]["creatureRequirements"]["core:sprite"].Integer() = 60;
	historical["leadership"]["creatureRequirements"]["new-horizons:wispUpgrade"].Integer() = 170;
	historical["leadership"]["creatureRequirements"].Struct().erase("core:firebird");
	historical["leadership"]["creatureRequirements"].Struct().erase("core:psychicElemental");
	const auto resolved = newHorizonsHeroes::resolveCapabilityRules(historical,
		HeroClassID(HeroClassID::decode("core:knight")));
	CMemorySerializer serializer;
	serializer.oser & resolved;
	JsonNode restored;
	serializer.iser & restored;
	EXPECT_EQ(restored, resolved);
	for(const auto & [identifier, expected] : {
		std::pair{"core:halberdier", 70}, {"core:stormElemental", 300},
		{"core:skeletonWarrior", 50}, {"core:gnollMarauder", 70},
		{"core:marksman", 110}, {"core:crusader", 180},
		{"core:royalGriffin", 260}, {"core:archangel", 780},
		{"core:sprite", 60}, {"new-horizons:wispUpgrade", 170},
		{"core:firebird", 0}, {"core:psychicElemental", 0}})
	{
		SCOPED_TRACE(identifier);
		EXPECT_EQ(newHorizonsHeroes::capabilityCreatureLeadershipRequirement(restored,
			CreatureID(CreatureID::decode(identifier))), expected);
	}
}

TEST(NewHorizonsCapabilityRules, CanonicalSiegeOutputsUseExactRatingFormulas)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode rules(JsonPath::builtin("config/newHorizonsCapabilities"));
	const auto resolved = newHorizonsHeroes::resolveCapabilityRules(rules,
		HeroClassID(HeroClassID::decode("core:knight")));

	for(const auto & [siege, ballista, firstAid] : {
		std::tuple{0, 50, 75}, std::tuple{20, 90, 135},
		std::tuple{40, 130, 195}, std::tuple{60, 170, 255}})
	{
		SCOPED_TRACE(siege);
		EXPECT_EQ(newHorizonsHeroes::capabilitySiegeOutput(resolved, siege, "ballistaDamage"), ballista);
		EXPECT_EQ(newHorizonsHeroes::capabilitySiegeOutput(resolved, siege, "firstAidHealing"), firstAid);
	}
}

TEST(NewHorizonsCapabilityRules, SavedBlacksmithInventoryPricesAndLegacyFallbackAreDataDriven)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode rules(JsonPath::builtin("config/newHorizonsCapabilities"));
	const auto inventory = newHorizonsHeroes::capabilityWarMachineShopInventory(rules);
	const std::array<ArtifactID, 3> expectedInventory = {
		ArtifactID::BALLISTA, ArtifactID::AMMO_CART, ArtifactID::FIRST_AID_TENT};
	ASSERT_EQ(inventory.size(), expectedInventory.size());
	EXPECT_EQ(inventory, std::vector<ArtifactID>(expectedInventory.begin(), expectedInventory.end()));
	EXPECT_FALSE(vstd::contains(inventory, ArtifactID::CATAPULT));

	struct FavoredMachine
	{
		const char * faction;
		ArtifactID artifact;
	};
	const std::array<FavoredMachine, 9> factions{{
		{"core:castle", ArtifactID::BALLISTA}, {"core:dungeon", ArtifactID::BALLISTA},
		{"core:conflux", ArtifactID::BALLISTA}, {"core:tower", ArtifactID::AMMO_CART},
		{"core:inferno", ArtifactID::AMMO_CART}, {"core:stronghold", ArtifactID::AMMO_CART},
		{"core:rampart", ArtifactID::FIRST_AID_TENT}, {"core:necropolis", ArtifactID::FIRST_AID_TENT},
		{"core:fortress", ArtifactID::FIRST_AID_TENT}}};
	for(const auto & entry : factions)
	{
		const FactionID faction(FactionID::decode(entry.faction));
		ASSERT_TRUE(faction.hasValue());
		EXPECT_EQ(rules["warMachineShop"]["favoredMachineByFaction"][entry.faction].String(),
			ArtifactID::encode(entry.artifact.getNum()));
		// Each town's shop stocks the universal Ballista and its local Cart and Tent variants,
		// not the original Cart and Tent. A favoured Ammo Cart discounts the local Cart
		// variant; Tent variants keep their own price.
		const auto local = newHorizonsHeroes::capabilityWarMachineShopInventory(rules, faction);
		ASSERT_EQ(local.size(), 3u);
		EXPECT_EQ(local.front(), ArtifactID(ArtifactID::BALLISTA));
		for(const auto original : {ArtifactID::AMMO_CART, ArtifactID::FIRST_AID_TENT})
			EXPECT_FALSE(newHorizonsHeroes::capabilityWarMachineShopPrice(rules, faction, original,
				ArtifactID(original).toArtifact()->getPrice()));
		for(const auto artifact : local)
		{
			const auto * entity = artifact.toArtifact();
			ASSERT_NE(entity, nullptr);
			const int basePrice = entity->getPrice();
			const auto price = newHorizonsHeroes::capabilityWarMachineShopPrice(rules,
				faction, artifact, basePrice);
			ASSERT_TRUE(price);
			const int expectedPrice = newHorizonsHeroes::favoredMachineCovers(entry.artifact, artifact)
				? static_cast<int>(((static_cast<int64_t>(basePrice) * 75 + 2500) / 5000) * 50)
				: basePrice;
			EXPECT_EQ(*price, expectedPrice);
		}
	}

	// A .75 multiplier exactly halfway between 50-Gold increments rounds up.
	const auto tie = newHorizonsHeroes::capabilityWarMachineShopPrice(rules,
		FactionID(FactionID::decode("core:castle")), ArtifactID::BALLISTA, 100);
	ASSERT_TRUE(tie);
	EXPECT_EQ(*tie, 100);

	JsonNode legacy = historicalCapabilityRulesV4();
	legacy["rulesetVersion"].Integer() = 3;
	legacy.Struct().erase("warMachineShop");
	legacy.Struct().erase("skeletonTransformer");
	EXPECT_TRUE(newHorizonsHeroes::capabilityWarMachineShopInventory(legacy).empty());
	EXPECT_FALSE(newHorizonsHeroes::capabilityWarMachineShopPrice(
		legacy, FactionID(FactionID::decode("core:castle")), ArtifactID::BALLISTA, 2500));

	const auto resolved = newHorizonsHeroes::resolveCapabilityRules(rules,
		HeroClassID(HeroClassID::decode("core:knight")));
	EXPECT_EQ(resolved["warMachineShop"]["favoredMachineByFaction"]["core:castle"].String(), "core:ballista");
}

TEST(NewHorizonsCapabilityRules, SiegeRatingBonusCannotBeSilentlyDroppedByOlderSaves)
{
	Bonus bonus(BonusDuration::ONE_WEEK, BonusType::SIEGE_RATING,
		BonusSource::TOWN_STRUCTURE, 20, BonusSourceID(ObjectInstanceID(1)));

	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_ADVENTURE_SPELL_UNLOCKS;
	EXPECT_THROW(old.oser & bonus, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());

	CMemorySerializer current;
	current.oser.version = ESerializationVersion::CURRENT;
	EXPECT_NO_THROW(current.oser & bonus);
	EXPECT_FALSE(current.extractBuffer().empty());
}

TEST(NewHorizonsCapabilityRules, LegacySnapshotsCannotAcquireCanonicalSiegeOutputs)
{
	const auto legacy = resolvedCapabilities();
	EXPECT_THROW(newHorizonsHeroes::capabilitySiegeRating(legacy, 0), std::runtime_error);
	EXPECT_THROW(newHorizonsHeroes::capabilitySiegeOutput(legacy, 0, "ballistaDamage"), std::runtime_error);
	EXPECT_THROW(newHorizonsHeroes::capabilitySiegeOutput(legacy, 20, "firstAidHealing"), std::runtime_error);
}

TEST(NewHorizonsCapabilityRules, NamedSchemaAndRealSettingsWrapperAcceptFullAndEmptyRejectMalformed)
{
	const JsonNode original(JsonPath::builtin("config/newHorizonsCapabilities"));
	const auto valid = [](const JsonNode & node)
	{
		return JsonUtils::validate(node, "vcmi:newHorizonsCapabilities", "native capability schema");
	};
	const auto wrapped = [](const JsonNode & node)
	{
		JsonNode settings;
		settings["heroes"]["newHorizonsCapabilities"] = node;
		return JsonUtils::validate(settings, "vcmi:gameSettings", "actual capability settings wrapper");
	};
	EXPECT_TRUE(valid(original));
	EXPECT_TRUE(wrapped(original));
	EXPECT_TRUE(valid(JsonNode(JsonMap{})));
	EXPECT_TRUE(wrapped(JsonNode(JsonMap{})));
	std::vector<JsonNode> invalid(10, original);
	invalid[0]["schemaVersion"].Integer() = 2;
	invalid[1]["classProfiles"]["core:knight"]["base"].Integer() = 0;
	invalid[2]["profile"]["perLevel"].Float() = 2.5;
	invalid[3]["leadership"]["globalScalePercent"].Integer() = 0;
	invalid[4]["leadership"]["upgradeMultiplierPercent"].Integer() = 0;
	invalid[5]["leadership"].Struct().erase("efficiencyPolicy");
	invalid[6]["siege"]["ballistaDamageMultiplier"].Vector()[3].Integer() = 101;
	invalid[7]["warMachineShop"]["inventory"].Vector()[0].String() = "core:catapult";
	invalid[8]["warMachineShop"]["favoredMachineByFaction"].Struct().erase("core:stronghold");
	invalid[9]["warMachineShop"]["favoredMachineByFaction"]["core:castle"].String() = "core:catapult";
	for(const auto & bad : invalid)
	{
		EXPECT_FALSE(valid(bad));
		EXPECT_FALSE(wrapped(bad));
		EXPECT_THROW(newHorizonsHeroes::validateCapabilityRules(bad, true), std::runtime_error);
	}
}

TEST(NewHorizonsCapabilityRules, HistoricalV5WorldCoverageAndV4SnapshotsDoNotFollowNewDefaults)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode original = historicalCapabilityRulesV5();
	auto missing = original;
	missing["armyCommand"]["classLevelIntervals"].Struct().erase(missing["armyCommand"]["classLevelIntervals"].Struct().begin());
	EXPECT_THROW(newHorizonsHeroes::validateCapabilityRules(missing, true), std::runtime_error);
	EXPECT_NO_THROW(newHorizonsHeroes::validateCapabilityRules(missing, false));
	auto unknown = original;
	unknown["armyCommand"]["classLevelIntervals"]["missing-mod:unknownClass"].Integer() = 3;
	EXPECT_THROW(newHorizonsHeroes::validateCapabilityRules(unknown, false), std::runtime_error);
	auto mutableDefaults = historicalCapabilityRulesV4();
	// A historical +20% class capture must survive the restored fresh defaults.
	mutableDefaults["classProfiles"]["core:knight"]["base"].Integer() = 1230;
	const auto saved = newHorizonsHeroes::resolveCapabilityRules(mutableDefaults,
		HeroClassID(HeroClassID::decode("core:knight")));
	mutableDefaults["classProfiles"].Struct().clear();
	mutableDefaults["siege"]["ballistaDamageMultiplier"].Vector()[3].Integer() = 99;
	EXPECT_EQ(newHorizonsHeroes::capabilityLeadershipRating(saved, 1), 1230);
	EXPECT_EQ(newHorizonsHeroes::capabilityBallistaMultiplier(saved, 3), 4);
	EXPECT_NO_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(saved));
}

TEST(NewHorizonsCapabilityRules, ExplicitSnapshotSuppliesClassGrowthAndSkillOnlySiege)
{
	const auto rules = resolvedCapabilities();
	EXPECT_NO_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(rules));
	EXPECT_EQ(newHorizonsHeroes::capabilityLeadership(rules, 4, 3, 0).capacity, 3380);
	for(int rank = 0; rank < 4; ++rank)
		EXPECT_EQ(newHorizonsHeroes::capabilityBallistaMultiplier(rules, rank), rank + 1);
	// Siege accepts no hero level, Attack, Defense or creature tier input.
	auto changed = rules;
	changed["profile"]["base"].Integer() = 1000000;
	EXPECT_EQ(newHorizonsHeroes::capabilityBallistaMultiplier(changed, 3), 4);
	EXPECT_EQ(newHorizonsHeroes::capabilityLeadership(rules, 4, 3, 0).capacity, 3380);
}

TEST(NewHorizonsCapabilityRules, AbsentIdentityIsLegacyNotPermissionToUseDefaults)
{
	const JsonNode legacy;
	EXPECT_NO_THROW(newHorizonsHeroes::validateCapabilityRules(legacy, true));
	EXPECT_NO_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(legacy));
	EXPECT_TRUE(newHorizonsHeroes::resolveCapabilityRules(legacy, HeroClassID(0)).isNull());
	EXPECT_THROW(newHorizonsHeroes::capabilityLeadership(legacy, 1, 0, 0), std::runtime_error);
	EXPECT_THROW(newHorizonsHeroes::capabilityBallistaMultiplier(legacy, 0), std::runtime_error);
}

TEST(NewHorizonsCapabilityRules, RejectsUnsupportedIdentityAndMalformedOrUnboundedFields)
{
	const auto original = resolvedCapabilities();
	for(const auto * key : {"schemaVersion", "rulesetVersion"})
	{
		auto rules = original;
		rules[key].Integer() = 2;
		EXPECT_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(rules), std::runtime_error);
	}
	for(double base : {-1.0, 0.0, 2.5, 1000001.0, std::numeric_limits<double>::infinity()})
	{
		auto rules = original;
		rules["profile"]["base"].Float() = base;
		EXPECT_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(rules), std::runtime_error);
	}
	auto unknown = original;
	unknown["siege"]["heroAttackCoefficient"].Integer() = 1;
	EXPECT_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(unknown), std::runtime_error);
	auto wrongShape = original;
	wrongShape["leadership"]["skillBonusPercent"].Vector().pop_back();
	EXPECT_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(wrongShape), std::runtime_error);
}

TEST(NewHorizonsCapabilityRules, RejectsOutOfRangeRanksAndUntrainedCapabilityBonuses)
{
	const auto rules = resolvedCapabilities();
	for(int rank : {-1, 4})
	{
		EXPECT_THROW(newHorizonsHeroes::capabilityLeadership(rules, 1, rank, 0), std::runtime_error);
		EXPECT_THROW(newHorizonsHeroes::capabilityBallistaMultiplier(rules, rank), std::runtime_error);
	}
	auto untrainedLeadership = rules;
	untrainedLeadership["leadership"]["skillBonusPercent"].Vector()[0].Integer() = 10;
	EXPECT_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(untrainedLeadership), std::runtime_error);
	auto untrainedSiege = rules;
	untrainedSiege["siege"]["ballistaDamageMultiplier"].Vector()[0].Integer() = 2;
	EXPECT_THROW(newHorizonsHeroes::validateResolvedCapabilityRules(untrainedSiege), std::runtime_error);
}

TEST(NewHorizonsCapabilityRules, OperationSiegeReadMatchesCapturedTablesAcrossFreshRanks)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	JsonNode authored(JsonPath::builtin("config/newHorizonsCapabilities"));
	auto saved = newHorizonsHeroes::resolveCapabilityRules(authored,
		HeroClassID(HeroClassID::decode("core:knight")));
	saved["siege"]["ballistaDamageMultiplier"].Vector()[2].Integer() = 7;
	saved["siege"]["siegeRating"].Vector()[2].Integer() = 77;
	saved["siege"]["directControlChance"].Vector()[2].Integer() = 47;
	authored["siege"]["siegeRating"].Vector()[2].Integer() = 88;
	for(int artillery = 0; artillery <= 3; ++artillery)
	{
		const newHorizonsHeroes::SiegeCapabilityRead read(saved, artillery);
		EXPECT_EQ(read.ballistaMultiplier(), newHorizonsHeroes::capabilityBallistaMultiplier(saved, artillery));
		for(int freshRank = 0; freshRank <= 3; ++freshRank)
		{
			EXPECT_EQ(read.siegeRating(freshRank), newHorizonsHeroes::capabilitySiegeRating(saved, freshRank));
			EXPECT_EQ(read.directControlChance(freshRank), newHorizonsHeroes::capabilityDirectControlChance(saved, freshRank));
		}
		EXPECT_EQ(read.siegeRating(2), 77);
		EXPECT_EQ(read.directControlChance(2), 47);
	}
}

TEST(NewHorizonsCapabilityRules, OperationSiegeReadPreservesLegacyAndRankErrors)
{
	const auto legacy = resolvedCapabilities();
	const auto failure = [](const auto & call)
	{
		try { call(); return std::string(); }
		catch(const std::runtime_error & error) { return std::string(error.what()); }
	};
	for(int rank = 0; rank <= 3; ++rank)
	{
		const newHorizonsHeroes::SiegeCapabilityRead read(legacy, rank);
		EXPECT_EQ(read.ballistaMultiplier(), newHorizonsHeroes::capabilityBallistaMultiplier(legacy, rank));
		for(int queried : {-1, 0, 3, 4})
		{
			EXPECT_EQ(failure([&] { read.siegeRating(queried); }),
				failure([&] { newHorizonsHeroes::capabilitySiegeRating(legacy, queried); }));
			EXPECT_EQ(failure([&] { read.directControlChance(queried); }),
				failure([&] { newHorizonsHeroes::capabilityDirectControlChance(legacy, queried); }));
		}
	}
	for(int invalid : {-1, 4})
		EXPECT_EQ(failure([&] { newHorizonsHeroes::SiegeCapabilityRead read(legacy, invalid); }),
			failure([&] { newHorizonsHeroes::capabilityBallistaMultiplier(legacy, invalid); }));
}

TEST(NewHorizonsCapabilityRules, OperationSiegeReadRejectsMalformedContextBeforeRankArithmetic)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode authored(JsonPath::builtin("config/newHorizonsCapabilities"));
	auto bad = newHorizonsHeroes::resolveCapabilityRules(authored,
		HeroClassID(HeroClassID::decode("core:knight")));
	bad["siege"]["ballistaDamageMultiplier"].Vector()[0].Integer() = 0;
	const auto failure = [](const auto & call)
	{
		try { call(); return std::string(); }
		catch(const std::runtime_error & error) { return std::string(error.what()); }
	};
	for(int rank : {-1, 0, 3, 4})
	{
		const auto original = failure([&] { newHorizonsHeroes::capabilityBallistaMultiplier(bad, rank); });
		ASSERT_FALSE(original.empty());
		EXPECT_EQ(failure([&] { newHorizonsHeroes::SiegeCapabilityRead read(bad, rank); }), original);
	}
	EXPECT_THROW(newHorizonsHeroes::capabilitySiegeRating(bad, 0), std::runtime_error);
	EXPECT_THROW(newHorizonsHeroes::capabilityDirectControlChance(bad, 0), std::runtime_error);
	const auto valid = newHorizonsHeroes::resolveCapabilityRules(authored,
		HeroClassID(HeroClassID::decode("core:knight")));
	for(int malformed = 0; malformed < 4; ++malformed)
	{
		auto context = valid;
		if(malformed == 0) context["siege"]["siegeRating"].Vector()[2].Integer() = -1;
		if(malformed == 1) context["siege"]["directControlChance"].Vector().pop_back();
		if(malformed == 2) context["siege"]["outputs"]["firstAidHealing"]["base"].Integer() = -1;
		if(malformed == 3) context["profile"]["base"].Integer() = 0;
		for(int rank : {-1, 0, 3, 4})
		{
			const auto original = failure([&] { newHorizonsHeroes::capabilityBallistaMultiplier(context, rank); });
			ASSERT_FALSE(original.empty());
			EXPECT_EQ(failure([&] { newHorizonsHeroes::SiegeCapabilityRead read(context, rank); }), original);
			EXPECT_EQ(failure([&] { newHorizonsHeroes::capabilitySiegeRating(context, rank); }), original);
			EXPECT_EQ(failure([&] { newHorizonsHeroes::capabilityDirectControlChance(context, rank); }), original);
		}
		EXPECT_THROW(newHorizonsHeroes::capabilitySiegeOutput(context, 0, "ballistaDamage"), std::runtime_error);
	}
}
