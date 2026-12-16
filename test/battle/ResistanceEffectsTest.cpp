/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceTestRules.h"

#include "../../lib/battle/resistance/ResistanceEffects.h"
#include "../../lib/battle/resistance/ResistanceRulesBlock.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/json/JsonNode.h"

// The arithmetic of a hostile effect under Magic Resistance and the rules of
// the installed effect table. Needs no game data: the configuration folder of
// the repository is enough.

namespace
{
JsonNode resistanceEffectsInstalled()
{
	const auto path = JsonPath::builtin("config/newHorizonsResistanceEffects");
	if(!CResourceHandler::get()->existsResource(path))
		return JsonNode();
	return JsonNode(path)["effects"];
}

int64_t resistanceEffectsMagnitude(int64_t original, int32_t shown, int32_t penetration, int32_t floor,
	resistance::MagnitudeRounding rounding = resistance::MagnitudeRounding::NEAREST)
{
	return resistance::resistedMagnitude(original, resistance::effectBasisPoints(shown, penetration, floor), rounding);
}

int32_t resistanceEffectsRounds(int32_t original, int32_t shown, int32_t penetration, int32_t floor)
{
	return resistance::resistedDuration(original, resistance::effectBasisPoints(shown, penetration, floor));
}
}

TEST(ResistanceEffectsTest, TheDesignExamplesAtFifteenTwentyFiveAndFifty)
{
	// Slow 30 (D9: halves away from zero).
	EXPECT_EQ(resistanceEffectsMagnitude(-30, 1500, 0, 0), -26);
	EXPECT_EQ(resistanceEffectsMagnitude(-30, 2500, 0, 0), -23);
	EXPECT_EQ(resistanceEffectsMagnitude(-30, 5000, 0, 0), -15);
	// The four marks, stored as whole percent.
	for(const auto & [original, expected] : std::vector<std::pair<int, std::array<int, 3>>>{
		{10, {9, 8, 5}}, {20, {17, 15, 10}}, {15, {13, 11, 8}}})
	{
		EXPECT_EQ(resistanceEffectsMagnitude(original, 1500, 0, 0), expected[0]) << original;
		EXPECT_EQ(resistanceEffectsMagnitude(original, 2500, 0, 0), expected[1]) << original;
		EXPECT_EQ(resistanceEffectsMagnitude(original, 5000, 0, 0), expected[2]) << original;
	}
	// Blind 3 rounds: 2 from Magic Resistance 34 up.
	EXPECT_EQ(resistanceEffectsRounds(3, 3300, 0, 0), 3);
	EXPECT_EQ(resistanceEffectsRounds(3, 3400, 0, 0), 2);
	EXPECT_EQ(resistanceEffectsRounds(1, 5000, 0, 0), 1);
	// Morale and Luck points never vanish.
	EXPECT_EQ(resistanceEffectsMagnitude(-1, 5000, 0, 0, resistance::MagnitudeRounding::NEAREST_MINIMUM_ONE), -1);
	EXPECT_EQ(resistanceEffectsMagnitude(-3, 2500, 0, 0, resistance::MagnitudeRounding::NEAREST_MINIMUM_ONE), -2);
}

TEST(ResistanceEffectsTest, PreciseCastingTheFloorsAndTheBetterOfTheTwo)
{
	// Precise Casting takes 20 points, never below none.
	EXPECT_EQ(resistance::effectBasisPoints(5000, 2000, 0), 3000);
	EXPECT_EQ(resistance::effectBasisPoints(1500, 2000, 0), 0);
	// Insistent Formula 65 / 75 / 85: at most 35 / 25 / 15 points are met.
	EXPECT_EQ(resistance::effectBasisPoints(5000, 0, 65), 3500);
	EXPECT_EQ(resistance::effectBasisPoints(5000, 0, 75), 2500);
	EXPECT_EQ(resistance::effectBasisPoints(5000, 0, 85), 1500);
	EXPECT_EQ(resistance::effectBasisPoints(1000, 0, 85), 1000);
	// The better result applies; the two do not add.
	EXPECT_EQ(resistance::effectBasisPoints(5000, 2000, 65), 3000);
	EXPECT_EQ(resistance::effectBasisPoints(5000, 2000, 85), 1500);
	// Durations under a floor round up: ceil(3 x 65%) = 2, ceil(3 x 85%) = 3.
	EXPECT_EQ(resistanceEffectsRounds(3, 5000, 0, 65), 2);
	EXPECT_EQ(resistanceEffectsRounds(3, 5000, 0, 85), 3);
	EXPECT_EQ(resistanceEffectsRounds(3, 5000, 2000, 0), 3);
	EXPECT_EQ(resistanceEffectsMagnitude(-30, 5000, 0, 65), -20);
}

TEST(ResistanceEffectsTest, EveryRowOfTheInstalledTableChangesOnlyWhatItsKindSays)
{
	const auto installed = resistanceEffectsInstalled();
	if(installed.isNull())
		GTEST_SKIP() << "the installed configuration is not mounted here";
	JsonNode rules;
	rules["resistance"]["effects"] = installed;
	for(const auto & [key, node] : installed.Struct())
	{
		const auto row = resistance::effectRow(rules, key);
		ASSERT_TRUE(row.has_value()) << key;
		for(const int shown : {1500, 2500, 5000})
			for(const int penetration : {0, 2000})
				for(const int floor : {0, 65, 75, 85})
				{
					const auto used = resistance::effectBasisPoints(shown, penetration, floor);
					const resistance::EffectTerms original{3, -20};
					const auto result = resistance::resistedEffect(row->kind, original, used, row->rounding);
					switch(row->kind)
					{
					case resistance::EffectKind::NUMERIC:
						EXPECT_EQ(result.duration, 3) << key;
						EXPECT_EQ(result.magnitude, resistance::resistedMagnitude(-20, used, row->rounding)) << key;
						EXPECT_LE(-result.magnitude, 20) << key;
						EXPECT_GE(-result.magnitude * 100, 20 * std::max(50, floor) - 100) << key;
						break;
					case resistance::EffectKind::ON_OFF:
						EXPECT_EQ(result.magnitude, -20) << key;
						EXPECT_EQ(result.duration, resistance::resistedDuration(3, used)) << key;
						break;
					default:
						if(row->kind == resistance::EffectKind::UNAFFECTED)
							EXPECT_EQ(result, original) << key;
						break;
					}
				}
	}
}

TEST(ResistanceEffectsTest, TheFourMarksAreNumericRowsOfTheInstalledTable)
{
	const auto installed = resistanceEffectsInstalled();
	if(installed.isNull())
		GTEST_SKIP() << "the installed configuration is not mounted here";
	JsonNode rules;
	rules["resistance"]["effects"] = installed;
	for(const char * mark : {"status:spellshock", "status:exposedWeakness", "status:warcastOpening", "status:shadowHex", "status:brittle"})
	{
		const auto row = resistance::effectRow(rules, mark);
		ASSERT_TRUE(row.has_value()) << mark;
		EXPECT_EQ(row->kind, resistance::EffectKind::NUMERIC) << mark;
		EXPECT_EQ(row->rounding, resistance::MagnitudeRounding::NEAREST) << mark;
		EXPECT_TRUE(resistance::rowScales(*row, BonusType::NONE)) << mark;
	}
}

TEST(ResistanceEffectsTest, EveryStatusRowOfTheInstalledTableIsBound)
{
	const auto installed = resistanceEffectsInstalled();
	if(installed.isNull())
		GTEST_SKIP() << "the installed configuration is not mounted here";
	for(const auto & [key, node] : installed.Struct())
		if(std::string_view(key).starts_with(resistance::STATUS_ROW_PREFIX))
			EXPECT_TRUE(resistance::statusNameBound(std::string_view(key).substr(resistance::STATUS_ROW_PREFIX.size()))) << key;
	EXPECT_EQ(resistance::statusNameOf("new-horizons:frostMantle.chill"), "frostMantleChill");
	EXPECT_EQ(resistance::statusNameOf("state:cartIgnition"), "");
	EXPECT_EQ(resistance::statusNameOf("core:slow"), "");
}

TEST(ResistanceEffectsTest, CaptureMergesTheInstalledTableAndRefusesAMissingOrUnboundRow)
{
	JsonNode installed;
	installed["core:slow"]["kind"].String() = "onOff";
	installed["status:frozen"]["kind"].String() = "unaffected";
	JsonNode withBlock;
	resistanceRulesForTests::optIn(withBlock);
	EXPECT_NO_THROW(resistance::completeCapturedEffects(withBlock, installed, {"core:slow"}));
	EXPECT_EQ(withBlock["resistance"]["effects"]["core:slow"]["kind"].String(), "onOff");

	JsonNode missing;
	resistanceRulesForTests::optIn(missing);
	try
	{
		resistance::completeCapturedEffects(missing, installed, {"core:slow", "core:blind"});
		FAIL() << "a negative timed spell without a row must refuse the rules";
	}
	catch(const std::runtime_error & error)
	{
		EXPECT_NE(std::string(error.what()).find("core:blind has no row"), std::string::npos) << error.what();
	}

	JsonNode unbound;
	resistanceRulesForTests::optIn(unbound);
	installed["status:noSuchMark"]["kind"].String() = "unaffected";
	EXPECT_THROW(resistance::completeCapturedEffects(unbound, installed, {}), std::runtime_error);

	// Rules without the block are left exactly as they were.
	JsonNode without;
	without["rulesetVersion"].Integer() = 3;
	const auto before = without;
	EXPECT_NO_THROW(resistance::completeCapturedEffects(without, installed, {"core:blind"}));
	EXPECT_EQ(without, before);
}
