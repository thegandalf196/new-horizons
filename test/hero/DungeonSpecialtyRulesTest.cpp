/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../lib/GameSettings.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <string_view>
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/filesystem/ResourcePath.h"
namespace
{
JsonNode dungeonAuthoredRules()
{
	return JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
}
}
TEST(DungeonSpecialtyRules, ShippedTableCapturesEveryAuthoredMechanic)
{
	const auto rules = newHorizonsHeroes::dungeonSpecialtyRules(dungeonAuthoredRules());
	ASSERT_TRUE(rules.goldSniffer && rules.runningStart && rules.siegeSapper && rules.plaguebearer
		&& rules.soulBinder && rules.mindtapManaPermille && rules.stonefall && rules.crystallizedMana
		&& rules.ironAndShadow && rules.featheredFeint && rules.mutatedBrood && rules.toxicSting);
	EXPECT_EQ(rules.mindtapManaPermille->at(1), 250);
	EXPECT_EQ(rules.mindtapManaPermille->at(10), 475);
	EXPECT_EQ(rules.mindtapManaPermille->at(21), 750);
	EXPECT_EQ(rules.mindtapManaPermille->at(50), 750);
	EXPECT_EQ(rules.ironAndShadow->at(1), 10);
	EXPECT_EQ(rules.ironAndShadow->at(21), 30);
}
TEST(DungeonSpecialtyRules, AbsenceKeepsHistoricalCapturedRules)
{
	auto raw = dungeonAuthoredRules();
	for(const auto * key : {"goldSniffer", "runningStart", "siegeSapper", "plaguebearer", "soulBinder",
		"mindtap", "stonefall", "crystallizedMana", "ironAndShadow", "featheredFeint", "mutatedBrood", "toxicSting"})
		raw["revisedSpecialties"].Struct().erase(key);
	for(const auto * key : {"core:alamar", "core:jeddite", "core:deemer"})
		raw["startingSkills"]["startingBookReplacements"].Struct().erase(key);
	EXPECT_FALSE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(raw));
	const auto rules = newHorizonsHeroes::dungeonSpecialtyRules(raw);
	EXPECT_FALSE(rules.plaguebearer || rules.soulBinder || rules.mindtapManaPermille || rules.stonefall
		|| rules.crystallizedMana || rules.ironAndShadow);
}
TEST(DungeonSpecialtyRules, CapturedRowsRequireDungeonFormatAndRejectInvalidBounds)
{
	auto raw = dungeonAuthoredRules();
	EXPECT_TRUE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(raw));
	JsonNode overlay;
	overlay["heroes"]["newHorizons"] = raw;
	EXPECT_TRUE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(overlay));
	raw["revisedSpecialties"]["mindtap"]["maximumManaPermille"].Integer() = 1001;
	EXPECT_THROW(newHorizonsHeroes::validateRevisedSpecialtiesSerialization(raw), std::runtime_error);
	raw = dungeonAuthoredRules();
	raw["revisedSpecialties"]["crystallizedMana"]["minimumManaPerCrystalPermille"].Integer() = 30000;
	EXPECT_THROW(newHorizonsHeroes::validateRevisedSpecialtiesSerialization(raw), std::runtime_error);
}

TEST(DungeonSpecialtyRules, BothWorldHeroContainersPreserveTheDungeonFormatClaim)
{
	const auto raw = dungeonAuthoredRules();
	for(const auto * key : {"newHorizons", "newHorizonsPerks"})
	{
		JsonNode overlay;
		overlay["heroes"][key] = raw;
		EXPECT_TRUE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(overlay));
	}
}

TEST(DungeonSpecialtyRules, EachNewStartingBookRefusesThePreviousWriterBeforeItsPrefix)
{
	for(const auto * hero : {"core:alamar", "core:jeddite", "core:deemer"})
	{
		auto raw = dungeonAuthoredRules();
		for(const auto * key : {"goldSniffer", "runningStart", "siegeSapper", "plaguebearer", "soulBinder",
			"mindtap", "stonefall", "crystallizedMana", "ironAndShadow", "featheredFeint", "mutatedBrood", "toxicSting"})
			raw["revisedSpecialties"].Struct().erase(key);
		for(const auto * key : {"core:alamar", "core:jeddite", "core:deemer"})
			if(std::string_view(key) != hero)
				raw["startingSkills"]["startingBookReplacements"].Struct().erase(key);
		ASSERT_TRUE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(raw)) << hero;
		GameSettings settings;
		settings.addOverride(EGameSettings::HEROES_NEW_HORIZONS, raw);
		CMemorySerializer old;
		old.oser.version = ESerializationVersion::NEW_HORIZONS_NECROPOLIS_SPECIALTIES;
		EXPECT_THROW(settings.serialize(old.oser), std::runtime_error) << hero;
		EXPECT_TRUE(old.extractBuffer().empty()) << hero;
		raw["startingSkills"]["startingBookReplacements"].Struct().erase(hero);
		EXPECT_FALSE(newHorizonsHeroes::requiresDungeonSpecialtyFormat(raw)) << hero;
	}
}
