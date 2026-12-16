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
	EXPECT_NO_THROW(newHorizonsNecromancy::validatePolicy(historical));
}

TEST(NewHorizonsNecromancyCapture, PerkStateRoundTripsCapturedPolicy)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	newHorizonsHeroes::PerkState current;
	current.replaceRules(necromancyCodecTest::admitted(necromancyCodecTest::Epoch::V2));
	ASSERT_EQ(current.getRules()[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 2);
	CMemorySerializer wire;
	ASSERT_NO_THROW(current.serialize(wire.oser));
	newHorizonsHeroes::PerkState restored;
	ASSERT_NO_THROW(restored.serialize(wire.iser));
	EXPECT_EQ(restored.getRules(), current.getRules());
}

TEST(NewHorizonsNecromancyCapture, SettingsRoundTripCapturedPolicy)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	GameSettings current;
	const auto rules = necromancyCodecTest::admitted(necromancyCodecTest::Epoch::V2);
	ASSERT_EQ(rules[newHorizonsNecromancy::POLICY_KEY]["version"].Integer(), 2);
	current.addOverride(EGameSettings::HEROES_NEW_HORIZONS_PERKS, rules);
	CMemorySerializer wire;
	ASSERT_NO_THROW(current.serialize(wire.oser));
	GameSettings decoded;
	ASSERT_NO_THROW(decoded.serialize(wire.iser));
	EXPECT_EQ(decoded.getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS), rules);
}
