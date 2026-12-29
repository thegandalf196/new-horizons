/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Load-time conversion of captures from before Handling of Hazardous Beasts (format 1211):
// the Fortress Skill keeps its identifier and takes the shipped block, Bulwark perks are
// refunded, Vanish becomes Permanent Shadow.
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsHazardousBeastsMigration.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/serializer/ESerializationVersion.h"

namespace
{
using newHorizonsHeroes::PerkSelection;

JsonNode skillBlock(const std::string & name, const std::vector<std::string> & perks)
{
	JsonNode block;
	block["name"].String() = name;
	for(const auto & perk : perks)
	{
		JsonNode row;
		row["id"].String() = perk;
		block["perks"].Vector().push_back(row);
	}
	return block;
}

JsonNode capture1211()
{
	JsonNode perks;
	perks["skills"]["new-horizons:bulwarkOfTheMire"] = skillBlock("Bulwark of the Mire",
		{"new-horizons:bulwarkOfTheMire.thickHide", "new-horizons:bulwarkOfTheMire.immovable"});
	perks["skills"]["new-horizons:shroudOfMalassa"] = skillBlock("Shroud of Nighon",
		{"new-horizons:shroudOfMalassa.encircledDoom", "new-horizons:shroudOfMalassa.vanish"});
	perks["skills"]["new-horizons:luck"] = skillBlock("Luck", {"new-horizons:luck.serendipity"});
	return perks;
}

JsonNode shipped()
{
	JsonNode perks;
	perks["hazardousBeastsPolicy"]["version"].Integer() = 1;
	perks["skills"]["new-horizons:bulwarkOfTheMire"] = skillBlock("Handling of Hazardous Beasts",
		{"new-horizons:bulwarkOfTheMire.healthySpecimens", "new-horizons:bulwarkOfTheMire.patientStalkers"});
	perks["skills"]["new-horizons:shroudOfMalassa"] = skillBlock("Shroud of Nighon",
		{"new-horizons:shroudOfMalassa.encircledDoom", "new-horizons:shroudOfMalassa.permanentShadow"});
	perks["skills"]["new-horizons:luck"] = skillBlock("Luck (shipped)", {"new-horizons:luck.serendipity"});
	return perks;
}
}

namespace migration = newHorizonsBeastsMigration;

TEST(HazardousBeastsMigration, EarlierCaptureTakesTheShippedFortressAndShroudBlocksAndTheMarker)
{
	const auto captured = capture1211();
	ASSERT_TRUE(migration::needsMigration(captured));
	const auto migrated = migration::migratedPerkRules(captured, shipped());
	EXPECT_FALSE(migration::needsMigration(migrated));
	EXPECT_TRUE(newHorizonsHeroes::usesHazardousBeastsPolicy(migrated));
	EXPECT_EQ(migrated["skills"]["new-horizons:bulwarkOfTheMire"]["name"].String(), "Handling of Hazardous Beasts");
	EXPECT_EQ(migrated["skills"]["new-horizons:shroudOfMalassa"]["perks"].Vector()[1]["id"].String(),
		"new-horizons:shroudOfMalassa.permanentShadow");
	// Other Skills keep what the game recorded.
	EXPECT_EQ(migrated["skills"]["new-horizons:luck"]["name"].String(), "Luck");
	// Converting twice is refused; a current capture is left alone.
	EXPECT_THROW(migration::migratedPerkRules(migrated, shipped()), std::runtime_error);
	EXPECT_FALSE(migration::needsMigration(shipped()));
	// Shipped rules without the marker cannot convert anything.
	auto unmarked = shipped();
	unmarked.Struct().erase("hazardousBeastsPolicy");
	EXPECT_THROW(migration::migratedPerkRules(captured, unmarked), std::runtime_error);
}

TEST(HazardousBeastsMigration, BulwarkPerksAreRefundedAndVanishBecomesPermanentShadow)
{
	const std::vector<PerkSelection> selected{
		{"new-horizons:luck", "new-horizons:luck.serendipity"},
		{"new-horizons:bulwarkOfTheMire", "new-horizons:bulwarkOfTheMire.thickHide"},
		{"new-horizons:shroudOfMalassa", "new-horizons:shroudOfMalassa.vanish"},
		{"new-horizons:bulwarkOfTheMire", "new-horizons:bulwarkOfTheMire.immovable"},
		{"new-horizons:shroudOfMalassa", "new-horizons:shroudOfMalassa.encircledDoom"}};
	const auto result = migration::migratedSelections(selected);
	EXPECT_EQ(result.refunded, 2);
	EXPECT_EQ(result.mapped, 1);
	ASSERT_EQ(result.selections.size(), 3);
	EXPECT_EQ(result.selections[0].perkId, "new-horizons:luck.serendipity");
	EXPECT_EQ(result.selections[1].perkId, "new-horizons:shroudOfMalassa.permanentShadow");
	EXPECT_EQ(result.selections[2].perkId, "new-horizons:shroudOfMalassa.encircledDoom");
}

TEST(HazardousBeastsMigration, StartingPerkRowsNamingARemovedPerkTakeTheShippedRows)
{
	JsonNode captured;
	auto & starts = captured["startingSkills"]["startingPerkProfiles"];
	starts["core:bron"].Vector().push_back(JsonNode());
	starts["core:bron"].Vector()[0]["skill"].String() = "new-horizons:bulwarkOfTheMire";
	starts["core:bron"].Vector()[0]["perk"].String() = "new-horizons:bulwarkOfTheMire.thickHide";
	starts["core:gem"].Vector().push_back(JsonNode());
	starts["core:gem"].Vector()[0]["skill"].String() = "new-horizons:luck";
	starts["core:gem"].Vector()[0]["perk"].String() = "new-horizons:luck.serendipity";
	JsonNode world;
	auto & shippedStarts = world["startingSkills"]["startingPerkProfiles"];
	shippedStarts["core:bron"].Vector().push_back(JsonNode());
	shippedStarts["core:bron"].Vector()[0]["skill"].String() = "new-horizons:bulwarkOfTheMire";
	shippedStarts["core:bron"].Vector()[0]["perk"].String() = "new-horizons:bulwarkOfTheMire.healthySpecimens";
	const auto migrated = migration::migratedDevelopment(captured, world);
	const auto & profiles = migrated["startingSkills"]["startingPerkProfiles"];
	EXPECT_EQ(profiles["core:bron"].Vector()[0]["perk"].String(), "new-horizons:bulwarkOfTheMire.healthySpecimens");
	EXPECT_EQ(profiles["core:gem"].Vector()[0]["perk"].String(), "new-horizons:luck.serendipity");
}

TEST(HazardousBeastsMigration, FormatsFrom1212HoldTheMarker)
{
	EXPECT_EQ(static_cast<int>(ESerializationVersion::NEW_HORIZONS_HAZARDOUS_BEASTS), 1212);
	EXPECT_GE(ESerializationVersion::CURRENT, ESerializationVersion::NEW_HORIZONS_HAZARDOUS_BEASTS);
	EXPECT_EQ(ESerializationVersion::MINIMAL, ESerializationVersion::NEW_HORIZONS_HERO_LEVEL_DRAWS);
	const auto marked = shipped();
	newHorizonsHeroes::RosterFormatSupport older{true, true, true, true, false};
	EXPECT_THROW(newHorizonsHeroes::validateRosterPolicyFormats(marked, JsonNode(), older, true), std::runtime_error);
	EXPECT_THROW(newHorizonsHeroes::validateRosterPolicyFormats(marked, JsonNode(), older, false), std::runtime_error);
	EXPECT_NO_THROW(newHorizonsHeroes::validateRosterPolicyFormats(capture1211(), JsonNode(), older, true));
	newHorizonsHeroes::RosterFormatSupport current{true, true, true, true, true};
	EXPECT_NO_THROW(newHorizonsHeroes::validateRosterPolicyFormats(marked, JsonNode(), current, true));
	auto wrongVersion = marked;
	wrongVersion["hazardousBeastsPolicy"]["version"].Integer() = 2;
	EXPECT_THROW(newHorizonsHeroes::usesHazardousBeastsPolicy(wrongVersion), std::runtime_error);
}
