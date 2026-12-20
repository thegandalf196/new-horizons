/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceTestRules.h"

#include "../../lib/battle/resistance/ResistanceRulesBlock.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/filesystem/ResourcePath.h"

// The `resistance` block of the magic rules: every refusal names what is
// wrong, and the effect table is read back as it was written. Needs no game
// data.

namespace
{
JsonNode rulesBlockTestRules()
{
	JsonNode rules;
	rules["rulesetVersion"].Integer() = 3;
	resistanceRulesForTests::optIn(rules);
	return rules;
}

std::string rulesBlockRefusal(const JsonNode & rules)
{
	try
	{
		resistance::validateRules(rules);
	}
	catch(const std::runtime_error & error)
	{
		return error.what();
	}
	return "";
}

template<typename Change>
std::string rulesBlockRefusalAfter(Change && change)
{
	auto rules = rulesBlockTestRules();
	change(rules["resistance"]);
	return rulesBlockRefusal(rules);
}

JsonNode rulesBlockRow(const char * kind)
{
	JsonNode row;
	row["kind"].String() = kind;
	return row;
}

JsonNode rulesBlockNumericRow(const char * type, const char * rounding)
{
	auto row = rulesBlockRow("numeric");
	row["magnitude"].Vector().emplace_back(std::string(type));
	row["rounding"].String() = rounding;
	return row;
}
}

TEST(ResistanceRulesBlockTest, TheTestBlockIsValidAndRulesWithoutABlockAreToo)
{
	EXPECT_EQ(rulesBlockRefusal(rulesBlockTestRules()), "");
	EXPECT_EQ(rulesBlockRefusal(JsonNode()), "");
	JsonNode older;
	older["rulesetVersion"].Integer() = 2;
	EXPECT_EQ(rulesBlockRefusal(older), "");
}

TEST(ResistanceRulesBlockTest, EachMissingOrMalformedNumberIsNamed)
{
	for(const char * key : {"penetrationCapBasisPoints", "magicShotReferenceDefense", "effectPenetrationBasisPoints", "refundDivisor"})
	{
		const auto missing = rulesBlockRefusalAfter([key](JsonNode & block) { block.Struct().erase(key); });
		EXPECT_NE(missing.find(key), std::string::npos) << key << ": " << missing;
		const auto fraction = rulesBlockRefusalAfter([key](JsonNode & block) { block[key].Float() = 1.5; });
		EXPECT_NE(fraction.find(key), std::string::npos) << key << ": " << fraction;
		const auto negative = rulesBlockRefusalAfter([key](JsonNode & block) { block[key].Integer() = -1; });
		EXPECT_NE(negative.find(key), std::string::npos) << key << ": " << negative;
	}
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block["penetrationCapBasisPoints"].Integer() = 5001; }),
		"Resistance rules need an integer penetrationCapBasisPoints in [0,5000]");
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block["magicShotReferenceDefense"].Integer() = 100; }),
		"Resistance rules need an integer magicShotReferenceDefense in [0,99]");
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block["effectPenetrationBasisPoints"].Integer() = 5001; }),
		"Resistance rules need an integer effectPenetrationBasisPoints in [0,5000]");
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block["refundDivisor"].Integer() = 0; }),
		"Resistance rules need an integer refundDivisor in [1,100000]");
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block["rulesetVersion"].Integer() = 2; }), "Resistance rules need rulesetVersion 1");
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block["floorPercent"].Integer() = 1; }), "Unknown Resistance rule: floorPercent");
}

TEST(ResistanceRulesBlockTest, TheInsistentFloorsAreFourPercentagesThatStartAtZeroAndDoNotFall)
{
	const auto with = [](std::initializer_list<int> floors)
	{
		return rulesBlockRefusalAfter([&floors](JsonNode & block)
		{
			block["insistentFloorPercentByRank"].Vector().clear();
			for(const int floor : floors)
				block["insistentFloorPercentByRank"].Vector().emplace_back(static_cast<int64_t>(floor));
		});
	};
	EXPECT_EQ(with({0, 65, 75, 85}), "");
	EXPECT_EQ(with({0, 0, 0, 100}), "");
	EXPECT_EQ(with({0, 65, 75}), "Resistance rules need insistentFloorPercentByRank with four entries");
	EXPECT_EQ(with({0, 65, 75, 85, 95}), "Resistance rules need insistentFloorPercentByRank with four entries");
	EXPECT_EQ(with({0, 75, 65, 85}), "Resistance rules need insistentFloorPercentByRank as integers in [0,100] that do not fall with rank");
	EXPECT_EQ(with({0, 65, 75, 101}), "Resistance rules need insistentFloorPercentByRank as integers in [0,100] that do not fall with rank");
	EXPECT_EQ(with({10, 65, 75, 85}), "Resistance rules need insistentFloorPercentByRank to start with 0 for no rank");
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block.Struct().erase("insistentFloorPercentByRank"); }),
		"Resistance rules need insistentFloorPercentByRank with four entries");
}

TEST(ResistanceRulesBlockTest, AMalformedEffectRowIsNamedWithItsFault)
{
	const auto with = [](const JsonNode & row)
	{
		return rulesBlockRefusalAfter([&row](JsonNode & block) { block["effects"]["core:slow"] = row; });
	};
	EXPECT_EQ(with(rulesBlockNumericRow("STACKS_INITIATIVE", "nearest")), "");
	EXPECT_EQ(with(rulesBlockRow("onOff")), "");
	EXPECT_EQ(with(rulesBlockRow("damageOverTime")), "");
	EXPECT_EQ(with(rulesBlockRow("unaffected")), "");
	EXPECT_EQ(with(JsonNode(std::string("numeric"))), "Resistance effect row core:slow is not an object");
	EXPECT_EQ(with(rulesBlockRow("sometimes")), "Resistance effect row core:slow needs kind numeric, onOff, damageOverTime or unaffected");
	EXPECT_EQ(with(JsonNode(JsonMap())), "Resistance effect row core:slow needs kind numeric, onOff, damageOverTime or unaffected");
	EXPECT_EQ(with(rulesBlockRow("numeric")), "Resistance effect row core:slow needs a magnitude list of bonus types");
	EXPECT_EQ(with(rulesBlockNumericRow("NOT_A_BONUS", "nearest")), "Resistance effect row core:slow names the unknown bonus type NOT_A_BONUS");
	EXPECT_EQ(with(rulesBlockNumericRow("MORALE", "upwards")), "Resistance effect row core:slow needs rounding towardZero, nearest or nearestMinimumOne");
	auto twice = rulesBlockNumericRow("MORALE", "nearest");
	twice["magnitude"].Vector().emplace_back(std::string("MORALE"));
	EXPECT_EQ(with(twice), "Resistance effect row core:slow names the bonus type MORALE twice");
	auto onOffWithMagnitude = rulesBlockNumericRow("MORALE", "nearest");
	onOffWithMagnitude["kind"].String() = "onOff";
	EXPECT_EQ(with(onOffWithMagnitude), "Resistance effect row core:slow has magnitude or rounding, which only a numeric effect takes");
	auto extra = rulesBlockRow("onOff");
	extra["chance"].Integer() = 1;
	EXPECT_EQ(with(extra), "Resistance effect row core:slow has the unknown key chance");
	EXPECT_EQ(rulesBlockRefusalAfter([](JsonNode & block) { block.Struct().erase("effects"); }), "Resistance rules need an effects object");
}

TEST(ResistanceRulesBlockTest, TheNumbersAndRowsAreReadBackFromTheCapturedRules)
{
	auto rules = rulesBlockTestRules();
	rules["resistance"]["effects"]["core:slow"] = rulesBlockNumericRow("STACKS_INITIATIVE", "nearest");
	rules["resistance"]["effects"]["core:blind"] = rulesBlockRow("onOff");
	ASSERT_EQ(rulesBlockRefusal(rules), "");
	const auto numbers = resistance::MagicRules::fromCapturedRules(rules);
	EXPECT_EQ(numbers.magicShotReferenceDefense, 12);
	EXPECT_EQ(numbers.effectPenetrationBasisPoints, 2000);
	EXPECT_EQ(numbers.insistentFloorPercentByRank, (std::array<int32_t, 4>{0, 65, 75, 85}));
	EXPECT_EQ(numbers.refundDivisor, 200);
	EXPECT_EQ(resistance::MagicRules::fromCapturedRules(JsonNode()), resistance::MagicRules());

	const auto slow = resistance::effectRow(rules, "core:slow");
	ASSERT_TRUE(slow.has_value());
	EXPECT_EQ(slow->kind, resistance::EffectKind::NUMERIC);
	EXPECT_EQ(slow->magnitude, std::vector<std::string>{"STACKS_INITIATIVE"});
	EXPECT_EQ(slow->rounding, resistance::MagnitudeRounding::NEAREST);
	const auto blind = resistance::effectRow(rules, "core:blind");
	ASSERT_TRUE(blind.has_value());
	EXPECT_EQ(blind->kind, resistance::EffectKind::ON_OFF);
	EXPECT_TRUE(blind->magnitude.empty());
	EXPECT_FALSE(resistance::effectRow(rules, "core:haste").has_value());
	EXPECT_FALSE(resistance::effectRow(JsonNode(), "core:slow").has_value());
}

TEST(ResistanceRulesBlockTest, MergingTheInstalledTableKeepsARowTheBlockAlreadyHas)
{
	auto block = resistanceRulesForTests::block();
	block["effects"]["core:slow"] = rulesBlockRow("unaffected");
	JsonNode installed;
	installed["core:slow"] = rulesBlockNumericRow("STACKS_INITIATIVE", "nearest");
	installed["core:blind"] = rulesBlockRow("onOff");
	resistance::mergeInstalledEffects(block, installed);
	EXPECT_EQ(block["effects"]["core:slow"]["kind"].String(), "unaffected");
	EXPECT_EQ(block["effects"]["core:blind"]["kind"].String(), "onOff");
	EXPECT_EQ(block["effects"].Struct().size(), 2);
	EXPECT_NO_THROW(resistance::validateEffectRows(block["effects"]));
}

TEST(ResistanceRulesBlockTest, TheInstalledEffectTableIsWellFormed)
{
	const auto path = JsonPath::builtin("config/newHorizonsResistanceEffects");
	if(!CResourceHandler::get()->existsResource(path))
		GTEST_SKIP() << "the installed configuration is not mounted here";
	const JsonNode installed(path);
	ASSERT_TRUE(installed["effects"].isStruct());
	EXPECT_NO_THROW(resistance::validateEffectRows(installed["effects"]));
	EXPECT_GE(installed["effects"].Struct().size(), 20);
	auto rules = rulesBlockTestRules();
	resistance::mergeInstalledEffects(rules["resistance"], installed["effects"]);
	EXPECT_EQ(rulesBlockRefusal(rules), "");
	const auto slow = resistance::effectRow(rules, "core:slow");
	ASSERT_TRUE(slow.has_value());
	EXPECT_EQ(slow->kind, resistance::EffectKind::NUMERIC);
}
