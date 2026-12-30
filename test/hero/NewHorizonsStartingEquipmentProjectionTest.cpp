/*
 * NewHorizonsStartingEquipmentProjectionTest.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include <limits>
#include "../../lib/GameLibrary.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/entities/hero/HeroStartingProjection.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/filesystem/ResourcePath.h"

namespace newHorizonsStartingEquipmentProjectionTest
{

using namespace newHorizonsHeroes;
namespace
{
StartingHeroContext configured()
{
	StartingHeroContext result;
	result.development = JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
	result.capabilities = JsonNode(JsonPath::builtin("config/newHorizonsCapabilities"));
	result.perks = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
	result.magic = JsonNode(JsonPath::builtin("config/newHorizonsMagic"));
	return result;
}
const CHero & prototype(const char * key)
{
	return *HeroTypeID(HeroTypeID::decode(key)).toHeroType();
}
size_t tentIndex(const StartingHeroProjection & projection)
{
	for(size_t index = 0; index < projection.army.size(); ++index)
		if(projection.army[index].creature.toCreature()->warMachine == ArtifactID::FIRST_AID_TENT)
			return index;
	throw std::runtime_error("Projected Tent missing");
}
}
TEST(NewHorizonsStartingEquipmentProjection, DefaultOnlyTentProbabilityBecomesCertain)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const char * key : {"core:rion", "core:verdish"})
	{
		SCOPED_TRACE(key);
		const auto view = projectStartingHero(prototype(key), configured());
		ASSERT_EQ(view.firstAidTentChance, 100);
		const auto chances = startingArmyChances(view, {}, {100, 88, 25});
		ASSERT_EQ(chances.size(), 3);
		EXPECT_EQ(chances[tentIndex(view)], 100);
		EXPECT_EQ(chances.front(), 100);
		EXPECT_EQ(chances.back(), 25);
	}
}
TEST(NewHorizonsStartingEquipmentProjection, AuthoredEmptyAndPresentEquipmentAreDistinct)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const char * key : {"core:rion", "core:verdish"})
		for(bool present : {false, true})
		{
			StartingHeroOverrides authored;
			authored.defaultEquipment = false;
			authored.authoredFirstAidTent = present;
			const auto view = projectStartingHero(prototype(key), configured(), authored);
			EXPECT_EQ(view.firstAidTentChance, present ? 100 : 0);
			const auto chances = startingArmyChances(view, authored, {100, 88, 25});
			EXPECT_EQ(chances[tentIndex(view)], present ? 100 : 0);
			EXPECT_EQ(chances.back(), 25);
		}
}
TEST(NewHorizonsStartingEquipmentProjection, DefaultEquipmentSurvivesAnAuthoredCreatureArmy)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	StartingHeroOverrides authored;
	authored.army = std::vector<CHero::InitialArmyStack>{{17, 17, CreatureID(CreatureID::decode("core:pikeman"))}};
	const auto view = projectStartingHero(prototype("core:rion"), configured(), authored);
	ASSERT_EQ(view.army.size(), 2);
	EXPECT_EQ(view.army.front().minAmount, 17);
	EXPECT_EQ(view.army.front().maxAmount, 17);
	EXPECT_EQ(view.firstAidTentChance, 100);
	EXPECT_EQ(startingArmyChances(view, authored, {100, 88, 25}), (std::vector<int>{100, 100}));
}
TEST(NewHorizonsStartingEquipmentProjection, CapturedLegacyAndOtherHeroesDoNotInventGuarantee)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto & hero = prototype("core:rion");
	auto captured = configured();
	captured.development = resolveHeroRules(captured.development, hero.heroClass->getId());
	captured.capabilities = resolveCapabilityRules(captured.capabilities, hero.heroClass->getId());
	captured.resolved = true;
	const auto view = projectStartingHero(hero, captured);
	EXPECT_FALSE(view.firstAidTentChance);
	EXPECT_EQ(startingArmyChances(view, {}, {100, 88, 25}), (std::vector<int>{100, 88, 25}));
	EXPECT_FALSE(guaranteesDefaultFirstAidTent(hero.getId(), JsonNode()));
	const auto ordinary = projectStartingHero(prototype("core:christian"), configured());
	EXPECT_FALSE(ordinary.firstAidTentChance);
	EXPECT_EQ(startingArmyChances(ordinary, {}, {100, 88, 25}), (std::vector<int>{100, 88, 25}));
}
TEST(NewHorizonsStartingEquipmentProjection, UnknownAuthoredEquipmentNeverClaimsCertainty)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	StartingHeroOverrides authored;
	authored.defaultEquipment = false;
	const auto view = projectStartingHero(prototype("core:rion"), configured(), authored);
	EXPECT_FALSE(view.firstAidTentChance);
}
TEST(NewHorizonsStartingEquipmentProjection, MissingRandomAndUnregisteredHeroIdentityAreSafe)
{
	const auto rules = configured().development;
	EXPECT_FALSE(guaranteesDefaultFirstAidTent(HeroTypeID(HeroTypeID::NONE), rules));
	EXPECT_FALSE(guaranteesDefaultFirstAidTent(HeroTypeID(HeroTypeID::RANDOM), rules));
	EXPECT_FALSE(guaranteesDefaultFirstAidTent(HeroTypeID(std::numeric_limits<int32_t>::max()), rules));
}

TEST(NewHorizonsStartingEquipmentProjection, SaveCampaignAndOngoingWorldDoNotClaimFreshDefaults)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto context = configured();
	context.freshEquipmentDefaults = false;
	const auto view = projectStartingHero(prototype("core:rion"), context);
	EXPECT_FALSE(view.firstAidTentChance);
	EXPECT_EQ(startingArmyChances(view, {}, {100, 88, 25}), (std::vector<int>{100, 88, 25}));
}

TEST(NewHorizonsStartingEquipmentProjection, SinglePerkPolicyGuaranteesFreshSpellbookWithAuthoredEmptyEquipment)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	StartingHeroOverrides authored;
	authored.defaultEquipment = false;
	authored.spellBook = false;
	EXPECT_TRUE(projectStartingHero(prototype("core:christian"), configured(), authored).spellBook);
	auto loaded = configured();
	loaded.freshEquipmentDefaults = false;
	EXPECT_FALSE(projectStartingHero(prototype("core:christian"), loaded, authored).spellBook);
	auto historical = configured();
	historical.development["startingSkills"]["startingPerksPolicyVersion"].Integer() = 3;
	historical.development["startingSkills"].Struct().erase("startingPerkProfiles");
	// Skills-only captures predate Cuthbert's three-Skill start.
	auto & cuthbert = historical.development["startingSkills"]["startingDevelopmentProfiles"]["core:cuthbert"]["skills"].Vector();
	cuthbert.pop_back();
	cuthbert.back()["skill"].String() = "new-horizons:spellcraft";
	EXPECT_FALSE(projectStartingHero(prototype("core:christian"), historical, authored).spellBook);
}


TEST(NewHorizonsStartingEquipmentProjection, FactionDefaultsExposeExactArtifactBeyondSharedTentCreature)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto & [hero, artifact] : {std::pair{"core:rion", "new-horizons:hospitallerPavilion"},
		std::pair{"core:gem", "new-horizons:groveSanctuary"},
		std::pair{"new-horizons:vulnavia", "new-horizons:embalmersPavilion"}})
	{
		SCOPED_TRACE(hero);
		const auto expected = ArtifactID(ArtifactID::decode(artifact));
		ASSERT_TRUE(expected.hasValue());
		const auto view = projectStartingHero(prototype(hero), configured());
		EXPECT_EQ(view.firstAidTentChance, 100);
		ASSERT_TRUE(view.firstAidTentArtifact);
		EXPECT_EQ(*view.firstAidTentArtifact, expected);
		EXPECT_EQ(startingArmyChances(view, {}, {})[tentIndex(view)], 100);
		EXPECT_EQ(std::ranges::count_if(view.army, [](const auto & row)
		{
			return row.creature.toCreature()->warMachine == ArtifactID::FIRST_AID_TENT;
		}), 1);
		StartingHeroOverrides empty;
		empty.defaultEquipment = false;
		empty.authoredFirstAidTent = false;
		const auto authored = projectStartingHero(prototype(hero), configured(), empty);
		EXPECT_EQ(authored.firstAidTentChance, 0);
		EXPECT_FALSE(authored.firstAidTentArtifact);
		empty.authoredFirstAidTent = true;
		empty.authoredFirstAidTentArtifact = ArtifactID::FIRST_AID_TENT;
		const auto existing = projectStartingHero(prototype(hero), configured(), empty);
		EXPECT_EQ(existing.firstAidTentChance, 100);
		EXPECT_EQ(existing.firstAidTentArtifact, ArtifactID::FIRST_AID_TENT);
	}
}

TEST(NewHorizonsStartingEquipmentProjection, HistoricalFactionAbsenceKeepsGenericAndGemDefaults)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto historical = configured();
	historical.capabilities["warMachineShop"].Struct().erase("inventoryByFaction");
	for(const char * hero : {"core:rion", "core:verdish"})
	{
		const auto view = projectStartingHero(prototype(hero), historical);
		EXPECT_EQ(view.firstAidTentArtifact, ArtifactID::FIRST_AID_TENT);
		EXPECT_EQ(view.firstAidTentChance, 100);
	}
	for(const char * hero : {"core:gem", "new-horizons:vulnavia"})
	{
		const auto view = projectStartingHero(prototype(hero), historical);
		EXPECT_FALSE(view.firstAidTentChance);
		EXPECT_FALSE(view.firstAidTentArtifact);
	}
}
}
