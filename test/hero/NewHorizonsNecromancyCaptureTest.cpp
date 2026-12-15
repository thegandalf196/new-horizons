/*
 * NewHorizonsNecromancyCaptureTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../HistoricalFactionPerkRules.h"
#include "HistoricalNecromancyCodec.h"
#include "../serializer/PreCaravanWorldFixture.h"
#include "../../lib/caravan/Caravan.h"
#include "../../lib/StartInfo.h"
#include "../../lib/GameSettings.h"
#include "../../lib/entities/hero/NewHorizonsNecromancyPolicy.h"
#include "../../lib/entities/hero/NewHorizonsPerkState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/QuestInfo.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <utility>
#include <vector>

namespace
{
JsonNode isolatedNecromancyRules(JsonNode rules)
{
	// These raw codec fixtures isolate Necromancy from later independent captures.
	rules = historicalFactionPerkRules(std::move(rules));
	rules.Struct().erase("sylvanTacticsPolicy");
	rules.Struct().erase("connoisseurPolicy");
	return rules;
}
JsonNode installedNecromancy(bool current = true)
{
	JsonNode rules = isolatedNecromancyRules(JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	if(!current)
		rules.Struct().erase(newHorizonsNecromancy::POLICY_KEY);
	rules.setOverrideFlag(true);
	return rules;
}

template<typename Value>
void rejectsBeforePrefix(Value & value)
{
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS,
		ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY})
	{
		CMemorySerializer old;
		old.oser.version = version;
		try
		{
			value.serialize(old.oser);
			FAIL() << "Expected captured Necromancy policy rejection";
		}
		catch(const std::runtime_error & error)
		{
			EXPECT_STREQ(error.what(), "Cannot discard captured Necromancy policy");
		}
		EXPECT_TRUE(old.extractBuffer().empty());
	}
}
}

TEST(NewHorizonsNecromancyCapture, RegistryRejectsMalformedPresentPolicyAndRetainsAbsentHistory)
{
	auto current = installedNecromancy();
	ASSERT_TRUE(newHorizonsNecromancy::policy(current));
	EXPECT_NO_THROW(newHorizonsHeroes::validatePerkRules(current));
	for(const auto & invalid : {JsonNode(), JsonNode(JsonMap{})})
	{
		auto forged = current;
		forged[newHorizonsNecromancy::POLICY_KEY] = invalid;
		EXPECT_THROW(newHorizonsHeroes::validatePerkRules(forged), std::runtime_error);
	}
	current[newHorizonsNecromancy::POLICY_KEY]["version"].Integer() = 3;
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(current), std::runtime_error);
	const auto historical = installedNecromancy(false);
	EXPECT_FALSE(newHorizonsNecromancy::policy(historical));
	EXPECT_NO_THROW(newHorizonsNecromancy::validatePolicySerialization(historical, false, false));
}

TEST(NewHorizonsNecromancyCapture, PerkStateRefusesLossyWriterAndRoundTripsBothPolicyEpochs)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	newHorizonsHeroes::PerkState current;
	current.replaceRules(necromancyCodecTest::admitted(necromancyCodecTest::Epoch::V2));
	ASSERT_EQ(current.getRules()[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 2);
	rejectsBeforePrefix(current);
	CMemorySerializer wire;
	ASSERT_NO_THROW(current.serialize(wire.oser));
	newHorizonsHeroes::PerkState restored;
	ASSERT_NO_THROW(restored.serialize(wire.iser));
	EXPECT_EQ(restored.getRules(), current.getRules());

	newHorizonsHeroes::PerkState historical;
	historical.replaceRules(necromancyCodecTest::admitted(necromancyCodecTest::Epoch::ABSENT));
	CMemorySerializer old;
	old.oser.version = old.iser.version = ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS;
	ASSERT_NO_THROW(historical.serialize(old.oser));
	// Reusing an object must erase its previously present policy.
	ASSERT_NO_THROW(restored.serialize(old.iser));
	EXPECT_EQ(restored.getRules(), historical.getRules());
	EXPECT_FALSE(newHorizonsNecromancy::policy(restored.getRules()));

	for(const auto version : {ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS,
		ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY})
	{
		CMemorySerializer forged;
		forged.iser.version = version;
		forged.oser & current.getRules();
		try
		{
			restored.serialize(forged.iser);
			FAIL() << "Expected captured Necromancy policy rejection";
		}
		catch(const std::runtime_error & error)
		{
			EXPECT_STREQ(error.what(), "Cannot discard captured Necromancy policy");
		}
	}
}

TEST(NewHorizonsNecromancyCapture, SettingsReaderRejectsBeforeReplacingExistingOverrides)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	GameSettings current;
	const auto rules = necromancyCodecTest::admitted(necromancyCodecTest::Epoch::V2);
	ASSERT_EQ(rules[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 2);
	current.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, rules);
	rejectsBeforePrefix(current);
	CMemorySerializer wire;
	ASSERT_NO_THROW(current.serialize(wire.oser));
	GameSettings decoded;
	ASSERT_NO_THROW(decoded.serialize(wire.iser));
	EXPECT_EQ(decoded.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), rules);

	const auto historical = necromancyCodecTest::admitted(necromancyCodecTest::Epoch::ABSENT);
	GameSettings target;
	target.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, historical);
	JsonNode raw;
	raw["heroes"]["newHorizonsPerks"] = rules;
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS,
		ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY})
	{
		CMemorySerializer forged;
		forged.iser.version = version;
		forged.oser & raw;
		try
		{
			target.serialize(forged.iser);
			FAIL() << "Expected captured Necromancy policy rejection";
		}
		catch(const std::runtime_error & error)
		{
			EXPECT_STREQ(error.what(), "Cannot discard captured Necromancy policy");
		}
		EXPECT_EQ(target.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), historical);
	}
	CMemorySerializer old;
	old.oser.version = old.iser.version = ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS;
	ASSERT_NO_THROW(target.serialize(old.oser));
	ASSERT_NO_THROW(decoded.serialize(old.iser));
	EXPECT_EQ(decoded.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), historical);
}

TEST(NewHorizonsNecromancyCapture, HeroAndEnclosingMapWritersRefuseBeforeTheirPrefixes)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto hero = std::make_shared<CGHeroInstance>(nullptr);
	hero->setHeroType(HeroTypeID(0));
	const auto rules = necromancyCodecTest::admitted(necromancyCodecTest::Epoch::V2);
	ASSERT_EQ(rules[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 2);
	// Capture only on this detached hero. Leave the enclosing map without a policy.
	const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState()).replaceRules(rules);
	rejectsBeforePrefix(*hero);
	CMap map(nullptr);
	historicalWorldTest::preparePlainWorld(map);
	ASSERT_NO_THROW(map.validateNewHorizonsNecromancyPolicySerialization(false, false));
	map.width = map.height = 1;
	map.mapLayers = {MapLayerId::SURFACE};
	map.initTerrain();
	map.objects.push_back(hero);
	rejectsBeforePrefix(map);
	map.objects.clear();
	map.addToHeroPool(hero);
	ASSERT_EQ(map.tryGetFromHeroPool(hero->getHeroTypeID()), hero.get());
	rejectsBeforePrefix(map);
	ASSERT_EQ(map.tryTakeFromHeroPool(hero->getHeroTypeID()), hero);
	EXPECT_TRUE(map.getHeroesInPool().empty());
	map.objects.clear(); // Remove the null ID reservation left by the pool API.
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, rules);
	rejectsBeforePrefix(map);
	CMemorySerializer wire;
	ASSERT_NO_THROW(map.serialize(wire.oser));
	CMap restored(nullptr);
	ASSERT_NO_THROW(restored.serialize(wire.iser));
	EXPECT_EQ(restored.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), rules);
}

TEST(NewHorizonsNecromancyCapture, WorldCaptureRejectsLossyWriterBeforePrefix)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	CGameState world;
	// Decode the absent caravan fields on this test-owned, uninitialized world.
	CMemorySerializer historical;
	historical.iser.version = ESerializationVersion::NEW_HORIZONS_REVISED_ORDERS;
	auto & settings = const_cast<caravans::Settings &>(world.getCaravanSettings());
	caravans::serializeState(historical.iser, settings, world.nextCaravanId,
		world.caravans, world.caravanGovernorDispatches);
	ASSERT_FALSE(world.getCaravanSettings().enabled);
	ASSERT_NO_THROW(world.validateNewHorizonsNecromancyPolicySerialization(false, false));
	world.replaceCapturedPerkRules(necromancyCodecTest::admitted(necromancyCodecTest::Epoch::V2));
	ASSERT_EQ(world.getHeroPerkRules()[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 2);
	rejectsBeforePrefix(world);
}

TEST(NewHorizonsNecromancyCapture, PublishedV1RulesRoundTripUnderTheirOriginalFormat)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto captured = necromancy087Test::rules();
	const auto published = necromancyCodecTest::published(necromancyCodecTest::Epoch::V1);
	ASSERT_FALSE(published.Struct().contains("commandPolicyVersion"));
	EXPECT_EQ(published["skills"]["new-horizons:necromancy"], captured["skills"]["new-horizons:necromancy"]);
	EXPECT_EQ(published[newHorizonsNecromancy::POLICY_KEY], captured[newHorizonsNecromancy::POLICY_KEY]);
	ASSERT_EQ(published[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 1);
	EXPECT_NO_THROW(newHorizonsNecromancy::validatePolicySerialization(published, true, false));

	// The published 1127 reader must accept the original rules followed by
	// the selection vector even if today's writer refuses to create this input.
	CMemorySerializer original;
	original.oser.version = original.iser.version = ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY;
	std::vector<newHorizonsHeroes::PerkSelection> selections;
	original.oser & published & selections;
	newHorizonsHeroes::PerkState fromOriginal;
	EXPECT_NO_THROW({
		fromOriginal.serialize(original.iser);
		EXPECT_EQ(fromOriginal.getRules(), published);
		EXPECT_TRUE(fromOriginal.getSelected().empty());
	});

	ASSERT_NO_THROW(newHorizonsHeroes::validatePerkRules(published));
	newHorizonsHeroes::PerkState state;
	state.replaceRules(published);
	CMemorySerializer wire;
	wire.oser.version = wire.iser.version = ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY;
	ASSERT_NO_THROW(state.serialize(wire.oser));
	newHorizonsHeroes::PerkState restored;
	ASSERT_NO_THROW(restored.serialize(wire.iser));
	EXPECT_EQ(restored.getRules(), published);

	GameSettings settings;
	settings.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, published);
	CMemorySerializer settingsWire;
	settingsWire.oser.version = settingsWire.iser.version = ESerializationVersion::NEW_HORIZONS_SKELETON_NECROMANCY;
	ASSERT_NO_THROW(settings.serialize(settingsWire.oser));
	GameSettings restoredSettings;
	ASSERT_NO_THROW(restoredSettings.serialize(settingsWire.iser));
	EXPECT_EQ(restoredSettings.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), published);
}
