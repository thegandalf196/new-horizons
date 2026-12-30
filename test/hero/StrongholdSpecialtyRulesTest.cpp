/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/filesystem/ResourcePath.h"

namespace strongholdSpecialtyRulesTest
{

namespace
{
using namespace newHorizonsHeroes;

JsonNode shippedHeroes()
{
	return JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
}
}

TEST(StrongholdSpecialtyRules, ShippedTableCapturesStaffbreaker)
{
	const auto rules = strongholdSpecialtyRules(shippedHeroes());
	ASSERT_TRUE(rules.staffbreaker);
	EXPECT_EQ(rules.staffbreaker->efficiencyPercent, 10);
	EXPECT_EQ(rules.staffbreaker->efficiencyPercentPerLevel, 1);
	EXPECT_EQ(rules.staffbreaker->maximumStacks, 3);
	EXPECT_NO_THROW(validateRevisedSpecialtiesSerialization(shippedHeroes()));
}

TEST(StrongholdSpecialtyRules, EachStackIsTenPlusHeroLevel)
{
	const auto staffbreaker = *strongholdSpecialtyRules(shippedHeroes()).staffbreaker;
	// The specification's scaling table: per stack and with all three stacks.
	constexpr std::array<std::pair<int, int>, 5> table{{{1, 11}, {5, 15}, {10, 20}, {20, 30}, {30, 40}}};
	for(const auto & [level, perStack] : table)
	{
		EXPECT_EQ(staffbreaker.percentPerStack(level), perStack) << "level " << level;
		EXPECT_EQ(staffbreaker.percentPerStack(level) * staffbreaker.maximumStacks, perStack * 3) << "level " << level;
	}
	EXPECT_EQ(staffbreaker.percentPerStack(20) * 2, 60) << "a level-20 Yog with 2 stacks gets +60 pp";
	EXPECT_EQ(staffbreaker.percentPerStack(0), 11) << "an unset level counts as level 1";
}

TEST(StrongholdSpecialtyRules, HistoricalCaptureKeepsConcussiveShot)
{
	auto heroes = shippedHeroes();
	heroes.Struct().erase("revisedSpecialties");
	EXPECT_EQ(strongholdSpecialtyRules(heroes), StrongholdSpecialtyRules{});
	// Removing only Yog's optional row preserves every unrelated Stronghold row.
	auto withoutRow = shippedHeroes();
	withoutRow["revisedSpecialties"].Struct().erase("staffbreaker");
	auto expected = strongholdSpecialtyRules(shippedHeroes());
	expected.staffbreaker.reset();
	EXPECT_EQ(strongholdSpecialtyRules(withoutRow), expected);
	EXPECT_FALSE(strongholdSpecialtyRules(withoutRow).staffbreaker);
	EXPECT_NO_THROW(validateRevisedSpecialtiesSerialization(withoutRow));
}

TEST(StrongholdSpecialtyRules, MalformedRowsAreRejected)
{
	const auto rejects = [](const char * field, int value)
	{
		auto heroes = shippedHeroes();
		heroes["revisedSpecialties"]["staffbreaker"][field].Integer() = value;
		EXPECT_THROW(strongholdSpecialtyRules(heroes), std::runtime_error) << field << '=' << value;
		EXPECT_THROW(validateRevisedSpecialtiesSerialization(heroes), std::runtime_error) << field << '=' << value;
	};
	rejects("efficiencyPercent", 0);
	rejects("efficiencyPercent", 101);
	rejects("efficiencyPercentPerLevel", -1);
	rejects("efficiencyPercentPerLevel", 11);
	rejects("maximumStacks", 0);
	rejects("maximumStacks", 11);
	auto extra = shippedHeroes();
	extra["revisedSpecialties"]["staffbreaker"]["unknown"].Integer() = 1;
	EXPECT_THROW(strongholdSpecialtyRules(extra), std::runtime_error);
	auto missing = shippedHeroes();
	missing["revisedSpecialties"]["staffbreaker"].Struct().erase("maximumStacks");
	EXPECT_THROW(strongholdSpecialtyRules(missing), std::runtime_error);
}

TEST(StrongholdSpecialtyRules, RecognizesNewCapturesAndPreservesHistoricalSpiritTeacher)
{
	JsonNode old;
	old["additionalSpecialties"]["spiritTeacher"]["mentorExperiencePercent"].Integer() = 25;
	EXPECT_FALSE(requiresStrongholdSpecialtyFormat(old));
	JsonNode world;
	world["heroes"]["newHorizons"]["revisedSpecialties"]["spiritTeacher"]["baseMentorPermille"].Integer() = 250;
	EXPECT_TRUE(requiresStrongholdSpecialtyFormat(world));
	JsonNode bookOnly;
	bookOnly["startingSkills"]["startingBookReplacements"]["core:terek"]["to"].String() = "new-horizons:confusion";
	EXPECT_TRUE(requiresStrongholdSpecialtyFormat(bookOnly));
	JsonNode perkOverlay;
	perkOverlay["heroes"]["newHorizonsPerks"] = bookOnly;
	EXPECT_TRUE(requiresStrongholdSpecialtyFormat(perkOverlay));
}
}
