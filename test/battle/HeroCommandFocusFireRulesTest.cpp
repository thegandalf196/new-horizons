/*
 * HeroCommandFocusFireRulesTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/battle/HeroCommand.h"
#include <limits>

namespace
{
JsonNode installedRules()
{
	const JsonNode config(JsonPath::builtin("config/newHorizonsCombat"));
	return config["combat"]["heroCommands"];
}

template<typename Change>
void expectRefused(Change && change, const std::string & what)
{
	auto rules = installedRules();
	change(rules);
	const auto before = rules;
	EXPECT_THROW(heroCommands::validateRules(rules), std::runtime_error) << what;
	EXPECT_EQ(rules, before) << what;
}

constexpr std::array RETIRED{HeroCommand::CHARGE, HeroCommand::RIPOSTE, HeroCommand::BRACE, HeroCommand::PROTECT,
	HeroCommand::FLANK, HeroCommand::VANGUARD, HeroCommand::ADVANCE, HeroCommand::AGGRESSIVE, HeroCommand::DEFENSIVE};
}

TEST(HeroCommandFocusFireRules, IdentifiersOfAllCommandsStayAsTheyWere)
{
	const std::vector<std::tuple<HeroCommand, int, std::string>> identifiers{
		{HeroCommand::CHARGE, 1, "charge"}, {HeroCommand::HOLD_THE_LINE, 2, "holdTheLine"},
		{HeroCommand::FOCUS_FIRE, 6, "focusFire"}, {HeroCommand::RIPOSTE, 8, "riposte"},
		{HeroCommand::BRACE, 9, "brace"}, {HeroCommand::PROTECT, 10, "protect"}, {HeroCommand::FLANK, 11, "flank"},
		{HeroCommand::SECOND_WIND, 12, "secondWind"}, {HeroCommand::FEINT, 13, "feint"},
		{HeroCommand::VANGUARD, 14, "vanguard"}, {HeroCommand::SPREAD_OUT, 15, "spreadOut"},
		{HeroCommand::PRESS_THE_ATTACK, 16, "pressTheAttack"}, {HeroCommand::STAND_READY, 17, "standReady"},
		{HeroCommand::VOLLEY, 18, "volley"}};
	for(const auto & [command, number, key] : identifiers)
	{
		EXPECT_EQ(static_cast<int>(command), number) << key;
		EXPECT_EQ(heroCommands::key(command), key);
	}
}

TEST(HeroCommandFocusFireRules, OnlyTheFourStancesAndFourOrdersCanBeUsed)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = installedRules();
	ASSERT_NO_THROW(heroCommands::validateRules(rules));
	EXPECT_EQ(rules["rulesetVersion"].Integer(), heroCommands::CURRENT_RULESET_VERSION);
	for(const auto command : heroCommands::STANCES)
	{
		EXPECT_TRUE(heroCommands::supportedByRules(rules, command)) << heroCommands::key(command);
		EXPECT_FALSE(heroCommands::needsTarget(command)) << heroCommands::key(command);
		EXPECT_EQ(heroCommands::pricePercent(rules, command), 10) << heroCommands::key(command);
	}
	for(const auto command : heroCommands::ORDERS)
	{
		EXPECT_TRUE(heroCommands::supportedByRules(rules, command)) << heroCommands::key(command);
		EXPECT_TRUE(heroCommands::needsTarget(command)) << heroCommands::key(command);
		EXPECT_EQ(heroCommands::pricePercent(rules, command), 0) << heroCommands::key(command);
	}
	for(const auto command : RETIRED)
	{
		EXPECT_FALSE(heroCommands::valid(command)) << heroCommands::key(command);
		EXPECT_FALSE(heroCommands::supportedByRules(rules, command)) << heroCommands::key(command);
	}
	EXPECT_FALSE(heroCommands::valid(static_cast<HeroCommand>(7)));
}

TEST(HeroCommandFocusFireRules, WithoutRulesThereAreNoCommands)
{
	const JsonNode null;
	JsonNode empty;
	empty.Struct();
	for(const auto & rules : {null, empty})
	{
		EXPECT_NO_THROW(heroCommands::validateRules(rules));
		EXPECT_FALSE(heroCommands::enabled(rules));
		EXPECT_FALSE(heroCommands::supportedByRules(rules, HeroCommand::FOCUS_FIRE));
	}
}

TEST(HeroCommandFocusFireRules, OtherVersionsAndLooseVersionNumbersAreRefused)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const int version : {0, 1, 2, 3, 4, 6})
		expectRefused([=](JsonNode & rules) { rules["rulesetVersion"].Integer() = version; }, "ruleset " + std::to_string(version));
	expectRefused([](JsonNode & rules) { rules["rulesetVersion"].Float() = 5.0; }, "ruleset 5.0");
	expectRefused([](JsonNode & rules) { rules["schemaVersion"].Float() = 1.0; }, "schema 1.0");
}

TEST(HeroCommandFocusFireRules, MissingAndUnknownFieldsAreRefused)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	expectRefused([](JsonNode & rules) { rules["other"].Integer() = 1; }, "unknown field");
	for(const auto * field : {"schemaVersion", "rulesetVersion", "warfarePolicyVersion", "perkBonuses", "commands"})
		expectRefused([=](JsonNode & rules) { rules.Struct().erase(field); }, field);
	expectRefused([](JsonNode & rules) { rules["commands"]["charge"] = rules["commands"]["focusFire"]; }, "retired command");
	for(const auto command : heroCommands::CANONICAL_COMMANDS)
	{
		const auto key = heroCommands::key(command);
		expectRefused([&](JsonNode & rules) { rules["commands"].Struct().erase(key); }, key);
		expectRefused([&](JsonNode & rules) { rules["commands"][key]["target"].String() = "enemyUnit"; }, key + " target");
		for(const auto * field : {"base", "attack", "defense", "cap"})
			expectRefused([&](JsonNode & rules) { rules["commands"][key]["percent"].Struct().erase(field); }, key + " " + field);
		expectRefused([&](JsonNode & rules)
		{
			rules["commands"][key]["kind"].String() = heroCommands::isStance(command) ? "order" : "stance";
		}, key + " kind");
	}
	expectRefused([](JsonNode & rules) { rules["commands"]["volley"].Struct().erase("pricePercent"); }, "stance without a price");
	expectRefused([](JsonNode & rules) { rules["commands"]["feint"]["pricePercent"].Integer() = 10; }, "Order with a price");
}

TEST(HeroCommandFocusFireRules, NumbersOutOfRangeAreRefused)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto * term : {"base", "attack", "defense"})
	{
		for(const double bad : {-1.0, 1000.5, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()})
		{
			auto rules = installedRules();
			rules["commands"]["focusFire"]["percent"][term].Float() = bad;
			EXPECT_THROW(heroCommands::validateRules(rules), std::runtime_error) << term << " " << bad;
		}
		expectRefused([=](JsonNode & rules) { rules["commands"]["focusFire"]["percent"][term].String() = "1"; }, term);
		for(const double good : {0.0, 1.5, 1000.0})
		{
			auto rules = installedRules();
			rules["commands"]["focusFire"]["percent"][term].Float() = good;
			EXPECT_NO_THROW(heroCommands::validateRules(rules)) << term << " " << good;
		}
	}
	for(const int cap : {-1, 0, heroCommands::MAX_EFFECT_PERCENT + 1})
		expectRefused([=](JsonNode & rules) { rules["commands"]["focusFire"]["percent"]["cap"].Integer() = cap; }, "cap");
	expectRefused([](JsonNode & rules) { rules["commands"]["focusFire"]["percent"]["cap"].Float() = 50.0; }, "cap 50.0");
	for(const int price : {-1, 91})
		expectRefused([=](JsonNode & rules) { rules["commands"]["volley"]["pricePercent"].Integer() = price; }, "price");
	for(const int bonus : {-1, 101})
		expectRefused([=](JsonNode & rules) { rules["perkBonuses"]["spearheadDamagePercent"].Integer() = bonus; }, "perk bonus");
}

TEST(HeroCommandFocusFireRules, WideCoefficientsCancelOverflowWithoutLosingResidual)
{
	JsonNode formula;
	formula["attack"].Float() = 1e308;
	formula["defense"].Float() = -1e308;
	for(const auto & [base, expected] : std::vector<std::pair<double, int>>{
		{1.5, 2}, {-1.5, -2}, {199.5, 200}, {-89.5, -90},
		{std::nextafter(1.5, 0.0), 1}, {std::nextafter(1.5, 2.0), 2},
		{std::nextafter(-1.5, 0.0), -1}, {std::nextafter(-1.5, -2.0), -2},
		{std::numeric_limits<double>::denorm_min(), 0}, {0, 0}})
	{
		formula["base"].Float() = base;
		EXPECT_EQ(heroCommands::coefficient(formula, 2, 2), expected);
	}
	formula["base"].Float() = 1.5;
	EXPECT_EQ(heroCommands::coefficient(formula, 1, 1), 0); // Preserve the old finite result, not exact2.
	formula["base"].Float() = 0;
	EXPECT_EQ(heroCommands::coefficient(formula, 3, 2), heroCommands::MAX_EFFECT_PERCENT);
	EXPECT_EQ(heroCommands::coefficient(formula, 2, 3), heroCommands::MIN_EFFECT_PERCENT);
	EXPECT_EQ(heroCommands::coefficient(formula, std::numeric_limits<int>::min(),
		std::numeric_limits<int>::min()), 0);
	formula["defense"].Float() = 1e308;
	EXPECT_EQ(heroCommands::coefficient(formula, std::numeric_limits<int>::max(),
		std::numeric_limits<int>::min()), heroCommands::MIN_EFFECT_PERCENT);
}

TEST(HeroCommandFocusFireRules, DifferentSignificandsAndExponentsCancelExactlyInOverflowFallback)
{
	JsonNode formula;
	formula["base"].Float() = 1.5;
	formula["attack"].Float() = std::ldexp(1.5, 1023);
	formula["defense"].Float() = -std::ldexp(1.0, 1023);
	// 2 * (1.5 * 2^1023) == 3 * 2^1023, both products overflow binary64.
	EXPECT_EQ(heroCommands::coefficient(formula, 2, 3), 2);
	formula["base"].Float() = -1.5;
	EXPECT_EQ(heroCommands::coefficient(formula, 2, 3), -2);
}

TEST(HeroCommandFocusFireRules, OrdinaryFiniteCoefficientRoundingRemainsUnchanged)
{
	JsonNode formula;
	formula["base"].Float() = 20.5;
	formula["attack"].Float() = 0.5;
	formula["defense"].Float() = -0.25;
	for(const int attack : {0, 1, 20, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()})
		for(const int defense : {0, 1, 20, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()})
		{
			const double oldValue = 20.5 + 0.5 * attack - 0.25 * defense;
			const int oldResult = static_cast<int>(std::lround(std::clamp(oldValue, -90.0, 200.0)));
			EXPECT_EQ(heroCommands::coefficient(formula, attack, defense), oldResult);
		}
}

TEST(HeroCommandFocusFireRules, InvalidNonfiniteCoefficientCannotReachIntegerConversion)
{
	JsonNode formula;
	formula["base"].Float() = 0;
	formula["attack"].Float() = 0;
	formula["defense"].Float() = 0;
	for(const char * term : {"base", "attack", "defense"})
	{
		for(const double invalid : {std::numeric_limits<double>::infinity(),
			-std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()})
		{
			formula[term].Float() = invalid;
			EXPECT_THROW(heroCommands::coefficient(formula, 2, 2), std::runtime_error);
			EXPECT_THROW(heroCommands::coefficient(formula, 0, 0), std::runtime_error);
		}
		formula[term].Float() = 0;
	}
}
