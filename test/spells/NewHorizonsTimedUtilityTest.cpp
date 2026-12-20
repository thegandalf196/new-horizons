/*
 * NewHorizonsTimedUtilityTest.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "../../lib/spells/NewHorizonsTimedUtility.h"
#include "../../lib/spells/NewHorizonsTimedStatusPlan.h"
#include <limits>

TEST(NewHorizonsTimedUtilityTest, ConfiguredTimerPreservesFallbackSignAndSingleExtension)
{
	using newHorizonsMagic::configuredTimedDuration;
	EXPECT_EQ(configuredTimedDuration(0, 7, true, 1), 7);
	EXPECT_EQ(configuredTimedDuration(2, 7, true, 1), 3);
	EXPECT_EQ(configuredTimedDuration(2, 7, false, 1), 2);
	EXPECT_EQ(configuredTimedDuration(-1, 7, true, 0), -1);
	EXPECT_EQ(configuredTimedDuration(-1, 7, true, 1), 0);
	EXPECT_EQ(configuredTimedDuration(std::numeric_limits<int32_t>::max(), 7, true, 1),
		std::numeric_limits<int32_t>::max());
}

TEST(NewHorizonsTimedUtilityTest, HolyArmorPreservesConfiguredBaseAndSinglePowerFloor)
{
	using newHorizonsMagic::holyArmorReduction;
	// Magic Resistance min(40, 25 + 0.15 x Spell Power).
	EXPECT_EQ(holyArmorReduction(25, 0, 12650, 25, true, 20), 25);
	EXPECT_EQ(holyArmorReduction(25, 0, 10000, 0, false), 25);
	EXPECT_EQ(holyArmorReduction(25, 40, 10000, 0, false), 31);
	EXPECT_EQ(holyArmorReduction(25, 100, 10000, 0, false), 40);
	// floor(14 x 3 / 20 x 1.265 x 1.25 x 1.20 x 1.20) = 4.
	EXPECT_EQ(holyArmorReduction(25, 14, 12650, 25, true, 20), 29);
	EXPECT_EQ(holyArmorReduction(25, 1000, 12650, 25, true, 20), 40);
	EXPECT_EQ(holyArmorReduction(25, 6, 10000, 0, false), 25);
	EXPECT_EQ(holyArmorReduction(25, 7, 10000, 0, false), 26);
	EXPECT_THROW(holyArmorReduction(25, 10, 10000, 0, false, -1), std::invalid_argument);
}

TEST(NewHorizonsTimedUtilityTest, ForgetfulnessCapsBeforeExtendAndEchoedDuration)
{
	using newHorizonsMagic::forgetfulnessBaseDuration;
	using newHorizonsMagic::durationWithCastExtensions;
	EXPECT_EQ(forgetfulnessBaseDuration(79, 10000, 0), 1);
	EXPECT_EQ(forgetfulnessBaseDuration(80, 10000, 0), 2);
	EXPECT_EQ(forgetfulnessBaseDuration(160, 10000, 0), 3);
	EXPECT_EQ(forgetfulnessBaseDuration(1000, 10000, 0), 3);
	EXPECT_EQ(forgetfulnessBaseDuration(51, 12650, 25), 2);
	EXPECT_EQ(durationWithCastExtensions(forgetfulnessBaseDuration(1000, 10000, 0), true, true), 5);
	EXPECT_EQ(durationWithCastExtensions(0, true, false), 0);
	EXPECT_EQ(durationWithCastExtensions(0, true, true), 1);
	EXPECT_EQ(durationWithCastExtensions(std::numeric_limits<int32_t>::max() - 1, true, true),
		std::numeric_limits<int32_t>::max());
	EXPECT_EQ(durationWithCastExtensions(std::numeric_limits<int32_t>::max(), true, true),
		std::numeric_limits<int32_t>::max());
}

TEST(TimedUtility, HeavenlyGaleKeepsFixedReductionOutsideAegisAndRecipientPowerRatios)
{
	// Ranged Resistance min(35, 25 + 0.10 x Spell Power), in basis points.
	EXPECT_EQ(newHorizonsMagic::heavenlyGaleReductionBasisPoints(0, 14500, 30, true, 25), 2500);
	EXPECT_EQ(newHorizonsMagic::heavenlyGaleReductionBasisPoints(40, 10000, 0, false), 2900);
	EXPECT_EQ(newHorizonsMagic::heavenlyGaleReductionBasisPoints(100, 10000, 0, false), 3500);
	// 10 x 1.20 x 1.25 = 15.
	EXPECT_EQ(newHorizonsMagic::heavenlyGaleReductionBasisPoints(1, 10000, 0, true, 25), 2515);
	EXPECT_EQ(newHorizonsMagic::heavenlyGaleReductionBasisPoints(10000, 14500, 30, true, 25), 3500);
}
