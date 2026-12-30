/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <array>
#include <limits>

namespace newHorizonsMagicArrowChargeTest
{

namespace
{
JsonNode chargeRules()
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	auto & arrow = rules["spells"]["core:magicArrow"];
	arrow["magicArrow"]["version"].Integer() = 1;
	arrow["directDamage"]["base"].Integer() = 20;
	arrow["directDamage"]["powerCoefficient"].Integer() = 20;
	return rules;
}
const SpellID ARROW(SpellID::MAGIC_ARROW);
}

TEST(NewHorizonsMagicArrowCharge, EveryLevelUsesRawPowerAndItsActualTotalPrice)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = chargeRules();
	const newHorizonsMagic::MagicArrowOverchargeModifiers overcharger{1};
	constexpr std::array damage{220, 420, 620, 820, 1020, 1220, 1420};
	constexpr std::array cost{2, 6, 15, 25, 38, 53, 70};
	for(int q = 0; q <= 6; ++q)
	{
		SCOPED_TRACE(q);
		EXPECT_EQ(newHorizonsMagic::magicArrowDamage(rules, ARROW, 200, 10, q, overcharger), damage[q]);
		EXPECT_EQ(newHorizonsMagic::magicArrowManaCost(rules, ARROW, 2, q), cost[q]);
		EXPECT_EQ(newHorizonsMagic::magicArrowManaCost(rules, ARROW, 1, q), cost[q] - 1);
		if(q <= 5)
			EXPECT_EQ(newHorizonsMagic::magicArrowDamage(rules, ARROW, 200, 10, q), damage[q]);
	}
}

TEST(NewHorizonsMagicArrowCharge, SchoolSpellcraftEmpowerAndSpecialtyScaleOnlyThePowerTermOnce)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = chargeRules();
	// Expert School (145%) x Expert Spellcraft (130%) = 18850 basis points.
	EXPECT_EQ(newHorizonsMagic::magicArrowDamageBasisPoints(rules, ARROW, 200, 10, 2, {}, 18850), 1151);
	EXPECT_EQ(newHorizonsMagic::magicArrowDamageBasisPoints(rules, ARROW, 200, 10, 2, {}, 18850, 25), 1433);
	EXPECT_EQ(newHorizonsMagic::magicArrowDamageBasisPoints(rules, ARROW, 200, 10, 2, {}, 18850, 0, 15), 1320);
	EXPECT_EQ(newHorizonsMagic::magicArrowDamageBasisPoints(rules, ARROW, 0, 10, 2, {}, 18850, 25, 15), 20);
}

TEST(NewHorizonsMagicArrowCharge, CapacityUsesEveryRawPowerBoundaryAndOnlyOneOverchargerLevel)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = chargeRules();
	for(const auto [power, expected] : std::array<std::pair<int, int>, 8>{{
		{0, 2}, {59, 2}, {60, 3}, {119, 3}, {120, 4}, {179, 4}, {180, 5}, {1000000, 5}}})
	{
		SCOPED_TRACE(power);
		EXPECT_EQ(newHorizonsMagic::magicArrowMaxOvercharge(rules, ARROW, power), expected);
		EXPECT_EQ(newHorizonsMagic::magicArrowMaxOvercharge(rules, ARROW, power, {1}), expected + 1);
	}
	// An accepted contextual power bonus does not open a higher charge level.
	EXPECT_FALSE(newHorizonsMagic::magicArrowDamageBasisPoints(rules, ARROW, 100, 10, 3, {}, 10000, 0, 0, 49));
}

TEST(NewHorizonsMagicArrowCharge, AffordableMaximumUsesTablePricesAndExactMana)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = chargeRules();
	EXPECT_EQ(newHorizonsMagic::magicArrowMaximumAffordableOvercharge(rules, ARROW, 200, 2, 14), 1);
	EXPECT_EQ(newHorizonsMagic::magicArrowMaximumAffordableOvercharge(rules, ARROW, 200, 2, 15), 2);
	EXPECT_EQ(newHorizonsMagic::magicArrowMaximumAffordableOvercharge(rules, ARROW, 200, 1, 14), 2);
	EXPECT_EQ(newHorizonsMagic::magicArrowMaximumAffordableOvercharge(rules, ARROW, 200, 2, 1), -1);
	EXPECT_EQ(newHorizonsMagic::magicArrowMaximumAffordableOvercharge(rules, ARROW, 200, 2, 70), 5);
	EXPECT_EQ(newHorizonsMagic::magicArrowMaximumAffordableOvercharge(rules, ARROW, 200, 2, 70, {1}), 6);
}

TEST(NewHorizonsMagicArrowCharge, InvalidSelectionsAndOtherSpellsNeverReceiveChargeEffects)
{
	const auto rules = chargeRules();
	for(const int q : {-1, 6, 7, std::numeric_limits<int>::max()})
		EXPECT_FALSE(newHorizonsMagic::magicArrowDamage(rules, ARROW, 200, 10, q));
	EXPECT_FALSE(newHorizonsMagic::magicArrowManaCost(rules, ARROW, 4, -1));
	EXPECT_FALSE(newHorizonsMagic::magicArrowManaCost(rules, ARROW, 4, 7));
	EXPECT_FALSE(newHorizonsMagic::magicArrowManaCost(rules, ARROW, std::numeric_limits<int32_t>::max(), 1));
	EXPECT_FALSE(newHorizonsMagic::magicArrowDamage(rules, SpellID::ICE_BOLT, 200, 10, 1));
	EXPECT_FALSE(newHorizonsMagic::magicArrowManaCost(rules, SpellID::ICE_BOLT, 4, 1));
}

TEST(NewHorizonsMagicArrowCharge, CurrentProfileRoundTripsAndRejectsUnsupportedSerialization)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto current = chargeRules();
	CMemorySerializer memory;
	memory.oser & current;
	JsonNode restored;
	memory.iser & restored;
	EXPECT_EQ(restored, current);
	EXPECT_EQ(newHorizonsMagic::magicArrowDamage(restored, ARROW, 100, 10, 1, {1}), 220);
	EXPECT_EQ(newHorizonsMagic::magicArrowManaCost(restored, ARROW, 2, 1), 6);
	EXPECT_THROW(newHorizonsMagic::validateMagicArrowChargeSerialization(current, false), std::runtime_error);
	EXPECT_NO_THROW(newHorizonsMagic::validateMagicArrowChargeSerialization(current, true));
	auto unsupported = current;
	unsupported["spells"]["core:magicArrow"].Struct().erase("magicArrow");
	EXPECT_FALSE(newHorizonsMagic::magicArrowOverchargeEnabled(unsupported, ARROW));
	EXPECT_THROW(newHorizonsMagic::validateMagicArrowSpellRow(unsupported, "core:magicArrow",
		unsupported["spells"]["core:magicArrow"]), std::runtime_error);
}

TEST(NewHorizonsMagicArrowCharge, CostAndDamageComeFromTheData)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto rules = chargeRules();
	auto & arrow = rules["spells"]["core:magicArrow"];
	arrow["directDamage"]["base"].Integer() = 30;
	arrow["directDamage"]["powerCoefficient"].Integer() = 10;
	for(auto & cost : arrow["costs"].Vector())
		cost.Integer() = 3;
	EXPECT_NO_THROW(newHorizonsMagic::validateMagicArrowChargeSerialization(rules, true));
	EXPECT_EQ(newHorizonsMagic::magicArrowDamage(rules, ARROW, 200, 10, 0), 130);
	EXPECT_EQ(newHorizonsMagic::magicArrowDamage(rules, ARROW, 200, 10, 1), 230);
	arrow["costs"].Vector().back().Integer() = 4;
	EXPECT_THROW(newHorizonsMagic::validateMagicArrowChargeSerialization(rules, true), std::runtime_error);
}

TEST(NewHorizonsMagicArrowCharge, UnknownVersionNullFractionalAndWrongIdentityProfilesReject)
{
	const auto valid = chargeRules();
	for(const int version : {0, 2})
	{
		auto invalid = valid;
		invalid["spells"]["core:magicArrow"]["magicArrow"]["version"].Integer() = version;
		EXPECT_THROW(newHorizonsMagic::validateMagicArrowChargeSerialization(invalid, true), std::runtime_error);
	}
	auto invalid = valid;
	invalid["spells"]["core:magicArrow"]["magicArrow"] = JsonNode();
	EXPECT_THROW(newHorizonsMagic::validateMagicArrowChargeSerialization(invalid, true), std::runtime_error);
	invalid = valid;
	invalid["spells"]["core:magicArrow"]["magicArrow"]["version"].Float() = 1.0;
	EXPECT_THROW(newHorizonsMagic::validateMagicArrowChargeSerialization(invalid, true), std::runtime_error);
	EXPECT_THROW(newHorizonsMagic::validateMagicArrowSpellRow(valid, "core:iceBolt",
		valid["spells"]["core:magicArrow"]), std::runtime_error);
}

TEST(NewHorizonsMagicArrowCharge, UnchangedDisintegrateHasTheActualCrossingAndEfficiencyRelationship)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = chargeRules();
	const auto disintegrate = newHorizonsMagic::spellDirectDamage(rules, "new-horizons:disintegrate");
	ASSERT_TRUE(disintegrate);
	ASSERT_EQ(disintegrate->base, 180);
	ASSERT_EQ(disintegrate->powerCoefficient, 50); // 180 + 50 for each point, 2.5 for each rating.
	const auto & costs = rules["spells"]["new-horizons:disintegrate"]["costs"].Vector();
	ASSERT_EQ(costs.size(), 4u);
	for(const auto & cost : costs)
		ASSERT_EQ(cost.Integer(), 13);
	EXPECT_EQ(disintegrate->evaluate(200, 10, 100), 680);
	EXPECT_EQ(newHorizonsMagic::magicArrowDamage(rules, ARROW, 320, 10, 2), 980);
	EXPECT_EQ(disintegrate->evaluate(320, 10, 100), 980);
	EXPECT_EQ(newHorizonsMagic::magicArrowDamage(rules, ARROW, 321, 10, 2), 983);
	EXPECT_EQ(disintegrate->evaluate(321, 10, 100), 982);
	for(const int power : {1, 35, 36, 45, 46, 49, 50, 64, 65, 99, 100, 106, 107, 149,
		150, 200, 319, 320, 321, 400, 800})
		for(const int coefficient : {10000, 12650, 18850})
		{
			const auto comparison = disintegrate->evaluateBasisPoints(power, 10, coefficient);
			for(int q = 0; q <= newHorizonsMagic::magicArrowMaxOvercharge(rules, ARROW, power, {1}); ++q)
			{
				SCOPED_TRACE(std::to_string(power) + "/" + std::to_string(coefficient) + "/" + std::to_string(q));
				const auto arrow = newHorizonsMagic::magicArrowDamageBasisPoints(rules, ARROW,
					power, 10, q, {1}, coefficient);
				const auto price = newHorizonsMagic::magicArrowManaCost(rules, ARROW, 2, q);
				ASSERT_TRUE(arrow);
				ASSERT_TRUE(price);
				if(q < 2)
					EXPECT_LT(*arrow, comparison);
				else
					EXPECT_LT(*arrow * 13, comparison * *price);
			}
		}
}
}
