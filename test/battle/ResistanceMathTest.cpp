/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../../lib/battle/resistance/ResistanceMath.h"

#include <limits>

// Data-free: pure arithmetic, no game library and no installed content.

// A named namespace keeps the using-declarations out of the other test sources
// that share a unity translation unit with this file.
namespace resistanceMathTest
{
using resistance::Kind;
using resistance::Source;
using resistance::EffectKind;
using resistance::MagnitudeRounding;
using resistance::EffectTerms;
using resistance::EFFECTIVE_CAP_BASIS_POINTS;
using resistance::rawBasisPoints;
using resistance::effectiveBasisPoints;
using resistance::usedBasisPoints;
using resistance::resolve;
using resistance::applyToDamage;
using resistance::resistedDuration;
using resistance::resistedMagnitude;
using resistance::resistedEffect;

namespace
{

Source source(const std::string & label, int32_t basisPoints, bool situational = false)
{
	Source result;
	result.sourceType = BonusSource::CREATURE_ABILITY;
	result.label = label;
	result.basisPoints = basisPoints;
	result.situational = situational;
	return result;
}

constexpr int64_t int64Max = std::numeric_limits<int64_t>::max();
constexpr int32_t int32Max = std::numeric_limits<int32_t>::max();

// The scalar rules are constant expressions, so the specification's headline
// numbers are also checked by the compiler on every platform.
static_assert(applyToDamage(100, 2500) == 75);
static_assert(applyToDamage(100, 4300) == 57);
static_assert(usedBasisPoints(5000, 2000) == 3000);
static_assert(resistedDuration(6, 5000) == 3);
static_assert(resistedMagnitude(-30, 5000, MagnitudeRounding::TOWARD_ZERO) == -15);
}

TEST(ResistanceMathTest, NoSourcesMeansNoResistance)
{
	for(const auto kind : {Kind::MELEE, Kind::RANGED, Kind::MAGIC})
	{
		const auto result = resolve(kind, {});
		EXPECT_EQ(result.kind, kind);
		EXPECT_TRUE(result.sources.empty());
		EXPECT_EQ(result.rawBasisPoints, 0);
		EXPECT_EQ(result.effectiveBasisPoints, 0);
		EXPECT_EQ(result.usedBasisPoints, 0);
		EXPECT_FALSE(result.capped());
		EXPECT_EQ(applyToDamage(100, result), 100);
	}
}

TEST(ResistanceMathTest, SourcesAddInPercentagePoints)
{
	const auto result = resolve(Kind::RANGED, {source("Skeletal Anatomy", 2500), source("Armorer", 1500)});
	EXPECT_EQ(result.rawBasisPoints, 4000);
	EXPECT_EQ(result.effectiveBasisPoints, 4000);
	EXPECT_EQ(result.usedBasisPoints, 4000);
	EXPECT_FALSE(result.capped());
	// Additive, not multiplicative: 0.75 * 0.85 would leave 63.75, not 60.
	EXPECT_EQ(applyToDamage(100, result), 60);
}

TEST(ResistanceMathTest, FractionalSourcesAddExactly)
{
	// Bulwark-style 0.15% steps and half percents must not drift.
	const auto result = resolve(Kind::MELEE, {source("a", 15), source("b", 15), source("c", 50), source("d", 1)});
	EXPECT_EQ(result.rawBasisPoints, 81);
	EXPECT_EQ(result.effectiveBasisPoints, 81);
}

TEST(ResistanceMathTest, SpecificationExampleIsCappedWithoutTouchingSources)
{
	const std::vector<Source> sources{source("Skeletal Anatomy", 2500), source("Expert Armorer", 1500), source("Heavenly Gale", 2000)};
	const auto result = resolve(Kind::RANGED, sources);
	EXPECT_EQ(result.rawBasisPoints, 6000);
	EXPECT_EQ(result.effectiveBasisPoints, 5000);
	EXPECT_EQ(result.usedBasisPoints, 5000);
	EXPECT_TRUE(result.capped());
	EXPECT_EQ(result.sources, sources);
}

TEST(ResistanceMathTest, ClampBoundaries)
{
	EXPECT_EQ(effectiveBasisPoints(-1), 0);
	EXPECT_EQ(effectiveBasisPoints(0), 0);
	EXPECT_EQ(effectiveBasisPoints(1), 1);
	EXPECT_EQ(effectiveBasisPoints(4999), 4999);
	EXPECT_EQ(effectiveBasisPoints(5000), 5000);
	EXPECT_EQ(effectiveBasisPoints(5001), 5000);
	EXPECT_EQ(effectiveBasisPoints(int64Max), 5000);
	EXPECT_EQ(effectiveBasisPoints(std::numeric_limits<int64_t>::min()), 0);
}

TEST(ResistanceMathTest, NegativeContributionsLowerTheSumButNeverBelowZero)
{
	const auto partly = resolve(Kind::MAGIC, {source("ward", 3000), source("curse", -1000)});
	EXPECT_EQ(partly.rawBasisPoints, 2000);
	EXPECT_EQ(partly.effectiveBasisPoints, 2000);

	const auto below = resolve(Kind::MAGIC, {source("ward", 1000), source("curse", -4000)});
	EXPECT_EQ(below.rawBasisPoints, -3000);
	EXPECT_EQ(below.effectiveBasisPoints, 0);
	EXPECT_EQ(applyToDamage(100, below), 100);
}

TEST(ResistanceMathTest, RemovingASourceRecalculatesFromTheRemainder)
{
	std::vector<Source> sources{source("Skeletal Anatomy", 2500), source("Expert Armorer", 1500), source("Heavenly Gale", 2000)};
	ASSERT_EQ(resolve(Kind::RANGED, sources).effectiveBasisPoints, 5000);

	// The cap hid 10 points; the expiring spell removes 20, so 10 become visible.
	sources.pop_back();
	const auto afterExpiry = resolve(Kind::RANGED, sources);
	EXPECT_EQ(afterExpiry.rawBasisPoints, 4000);
	EXPECT_EQ(afterExpiry.effectiveBasisPoints, 4000);
	EXPECT_FALSE(afterExpiry.capped());

	sources.erase(sources.begin());
	EXPECT_EQ(resolve(Kind::RANGED, sources).effectiveBasisPoints, 1500);
	sources.clear();
	EXPECT_EQ(resolve(Kind::RANGED, sources).effectiveBasisPoints, 0);
}

TEST(ResistanceMathTest, SumOfExtremeSourcesDoesNotOverflow)
{
	const std::vector<Source> high(1000, source("max", int32Max));
	EXPECT_EQ(rawBasisPoints(high), int64_t{1000} * int32Max);
	EXPECT_EQ(resolve(Kind::MELEE, high).effectiveBasisPoints, 5000);

	const std::vector<Source> low(1000, source("min", std::numeric_limits<int32_t>::min()));
	EXPECT_EQ(resolve(Kind::MELEE, low).effectiveBasisPoints, 0);
}

TEST(ResistanceMathTest, PenetrationIsFlatPointsAfterTheCap)
{
	// Specification: 50% effective against 20 points of penetration leaves 30%.
	const auto capped = resolve(Kind::MAGIC, {source("a", 4000), source("b", 4000)}, 2000);
	EXPECT_EQ(capped.rawBasisPoints, 8000);
	EXPECT_EQ(capped.effectiveBasisPoints, 5000);
	EXPECT_EQ(capped.penetrationBasisPoints, 2000);
	EXPECT_EQ(capped.usedBasisPoints, 3000);
	EXPECT_EQ(applyToDamage(100, capped), 70);

	EXPECT_EQ(usedBasisPoints(5000, 0), 5000);
	EXPECT_EQ(usedBasisPoints(5000, 4999), 1);
	EXPECT_EQ(usedBasisPoints(5000, 5000), 0);
	EXPECT_EQ(usedBasisPoints(5000, 5001), 0);
	EXPECT_EQ(usedBasisPoints(1000, 2500), 0);
	EXPECT_EQ(usedBasisPoints(0, 2500), 0);
	EXPECT_EQ(usedBasisPoints(3000, int64Max), 0);
}

TEST(ResistanceMathTest, NegativePenetrationNeverCreatesExtraResistance)
{
	EXPECT_EQ(usedBasisPoints(3000, -2000), 3000);
	EXPECT_EQ(usedBasisPoints(5000, std::numeric_limits<int64_t>::min()), 5000);
	const auto result = resolve(Kind::MELEE, {source("a", 3000)}, -2000);
	EXPECT_EQ(result.penetrationBasisPoints, 0);
	EXPECT_EQ(result.usedBasisPoints, 3000);
}

TEST(ResistanceMathTest, UsedNeverExceedsTheCapEvenFromBadInput)
{
	EXPECT_EQ(usedBasisPoints(9000, 0), 5000);
	EXPECT_EQ(usedBasisPoints(-500, 0), 0);
	EXPECT_EQ(applyToDamage(100, 9000), 50);
	EXPECT_EQ(applyToDamage(100, -500), 100);
}

TEST(ResistanceMathTest, SpecificationDamageTable)
{
	EXPECT_EQ(applyToDamage(100, 0), 100);
	EXPECT_EQ(applyToDamage(100, 1000), 90);
	EXPECT_EQ(applyToDamage(100, 2500), 75);
	EXPECT_EQ(applyToDamage(100, 4000), 60);
	EXPECT_EQ(applyToDamage(100, 5000), 50);
}

TEST(ResistanceMathTest, DamageRoundsDownAndLeavesMinimumDamageToTheCaller)
{
	EXPECT_EQ(applyToDamage(1, 5000), 0);
	EXPECT_EQ(applyToDamage(1, 1), 0);
	EXPECT_EQ(applyToDamage(1, 0), 1);
	EXPECT_EQ(applyToDamage(2, 5000), 1);
	EXPECT_EQ(applyToDamage(3, 5000), 1);
	EXPECT_EQ(applyToDamage(99, 2500), 74);
	EXPECT_EQ(applyToDamage(101, 2500), 75);
	EXPECT_EQ(applyToDamage(9999, 1), 9998);
	EXPECT_EQ(applyToDamage(10000, 1), 9999);
	EXPECT_EQ(applyToDamage(10001, 1), 9999);
	EXPECT_EQ(applyToDamage(0, 5000), 0);
	EXPECT_EQ(applyToDamage(-7, 5000), -7);
}

TEST(ResistanceMathTest, DamageIsExactWhereFloatingPointIsNot)
{
	// 100 * 0.57 evaluates to 56.999... in binary floating point.
	EXPECT_EQ(applyToDamage(100, 4300), 57);
	for(int32_t used = 0; used <= EFFECTIVE_CAP_BASIS_POINTS; ++used)
	{
		ASSERT_EQ(applyToDamage(10000, used), 10000 - used);
		ASSERT_EQ(applyToDamage(20000, used), 2 * (10000 - used));
	}
	for(int64_t damage = 0; damage <= 300; ++damage)
		for(int32_t used = 0; used <= EFFECTIVE_CAP_BASIS_POINTS; used += 25)
			ASSERT_EQ(applyToDamage(damage, used), damage * (10000 - used) / 10000) << damage << " at " << used;
}

TEST(ResistanceMathTest, DamageIsSafeAcrossTheWholeRange)
{
	EXPECT_EQ(applyToDamage(int64Max, 0), int64Max);
	// int64Max = 922337203685477 * 10000 + 5807
	EXPECT_EQ(applyToDamage(int64Max, 5000), int64_t{922337203685477} * 5000 + 2903);
	EXPECT_EQ(applyToDamage(int64Max, 1), int64_t{922337203685477} * 9999 + 5806);
	EXPECT_EQ(applyToDamage(std::numeric_limits<int64_t>::min(), 5000), std::numeric_limits<int64_t>::min());
}

TEST(ResistanceMathTest, ResistanceIsAppliedOncePerBreakdown)
{
	const auto result = resolve(Kind::MELEE, {source("a", 2500), source("b", 2500)});
	// One application of the summed value; never one application per source.
	EXPECT_EQ(applyToDamage(1000, result), 500);
	EXPECT_NE(applyToDamage(applyToDamage(1000, 2500), 2500), 500);
}

TEST(ResistanceMathTest, SituationalSourcesCountButStayMarked)
{
	const auto result = resolve(Kind::MELEE, {source("Stone Skin", 1000), source("Defending", 2000, true)});
	EXPECT_EQ(result.effectiveBasisPoints, 3000);
	EXPECT_FALSE(result.sources[0].situational);
	EXPECT_TRUE(result.sources[1].situational);
}

TEST(ResistanceMathTest, SpecificationDurationTable)
{
	const std::array<std::array<int32_t, 4>, 6> table{{
		{1, 1, 1, 1}, {2, 2, 2, 1}, {3, 3, 3, 2}, {4, 4, 3, 2}, {5, 5, 4, 3}, {6, 6, 5, 3}}};
	for(const auto & [rounds, none, quarter, half] : table)
	{
		EXPECT_EQ(resistedDuration(rounds, 0), none) << rounds;
		EXPECT_EQ(resistedDuration(rounds, 2500), quarter) << rounds;
		EXPECT_EQ(resistedDuration(rounds, 5000), half) << rounds;
	}
}

TEST(ResistanceMathTest, DurationBoundaries)
{
	// Rounds up, so one basis point short of a whole round changes nothing.
	EXPECT_EQ(resistedDuration(3, 3333), 3);
	EXPECT_EQ(resistedDuration(3, 3334), 2);
	EXPECT_EQ(resistedDuration(2, 4999), 2);
	EXPECT_EQ(resistedDuration(2, 5000), 1);
	EXPECT_EQ(resistedDuration(10, 1), 10);
	EXPECT_EQ(resistedDuration(10, 1000), 9);
	EXPECT_EQ(resistedDuration(10000, 1), 9999);
	// Never zero, never extended, never reduced beyond the cap.
	EXPECT_EQ(resistedDuration(1, 5000), 1);
	EXPECT_EQ(resistedDuration(4, -2000), 4);
	EXPECT_EQ(resistedDuration(4, 9000), 2);
	// Nothing to reduce.
	EXPECT_EQ(resistedDuration(0, 5000), 0);
	EXPECT_EQ(resistedDuration(-1, 5000), -1);
	EXPECT_EQ(resistedDuration(int32Max, 0), int32Max);
	EXPECT_EQ(resistedDuration(int32Max, 5000), int32Max / 2 + 1);
}

TEST(ResistanceMathTest, DurationNeverGrowsAndNeverDropsBelowOne)
{
	for(int32_t rounds = 1; rounds <= 60; ++rounds)
		for(int32_t magic = 0; magic <= EFFECTIVE_CAP_BASIS_POINTS; magic += 10)
		{
			const auto result = resistedDuration(rounds, magic);
			ASSERT_GE(result, 1);
			ASSERT_LE(result, rounds);
			ASSERT_GE(result, (rounds + 1) / 2);
		}
}

TEST(ResistanceMathTest, MagnitudeOfPercentagesScalesExactly)
{
	// Owner example: a 30% Slow becomes 15% at 50% Magic Resistance.
	EXPECT_EQ(resistedMagnitude(30, 5000, MagnitudeRounding::TOWARD_ZERO), 15);
	EXPECT_EQ(resistedMagnitude(-30, 5000, MagnitudeRounding::TOWARD_ZERO), -15);
	// In basis points no precision is lost: 30% at 25% is 22.5%.
	EXPECT_EQ(resistedMagnitude(3000, 2500, MagnitudeRounding::TOWARD_ZERO), 2250);
	EXPECT_EQ(resistedMagnitude(-3000, 2500, MagnitudeRounding::TOWARD_ZERO), -2250);
	EXPECT_EQ(resistedMagnitude(30, 2500, MagnitudeRounding::TOWARD_ZERO), 22);
	EXPECT_EQ(resistedMagnitude(-30, 2500, MagnitudeRounding::TOWARD_ZERO), -22);
	EXPECT_EQ(resistedMagnitude(30, 2500, MagnitudeRounding::NEAREST), 23);
	EXPECT_EQ(resistedMagnitude(-30, 2500, MagnitudeRounding::NEAREST), -23);
	EXPECT_EQ(resistedMagnitude(30, 0, MagnitudeRounding::TOWARD_ZERO), 30);
	EXPECT_EQ(resistedMagnitude(1, 5000, MagnitudeRounding::TOWARD_ZERO), 0);
	EXPECT_EQ(resistedMagnitude(1, 4999, MagnitudeRounding::NEAREST), 1);
	EXPECT_EQ(resistedMagnitude(1, 5000, MagnitudeRounding::NEAREST), 1);
	EXPECT_EQ(resistedMagnitude(1, 1, MagnitudeRounding::TOWARD_ZERO), 0);
}

TEST(ResistanceMathTest, SmallWholeMagnitudesRoundToNearestWithMinimumOne)
{
	const auto reduce = [](int64_t magnitude, int32_t magic)
	{
		return resistedMagnitude(magnitude, magic, MagnitudeRounding::NEAREST_MINIMUM_ONE);
	};
	// Morale or Luck -1..-3 at 50%: 0.5 -> 1, 1.0 -> 1, 1.5 -> 2.
	EXPECT_EQ(reduce(-1, 5000), -1);
	EXPECT_EQ(reduce(-2, 5000), -1);
	EXPECT_EQ(reduce(-3, 5000), -2);
	// At 25%: 0.75 -> 1, 1.5 -> 2, 2.25 -> 2.
	EXPECT_EQ(reduce(-1, 2500), -1);
	EXPECT_EQ(reduce(-2, 2500), -2);
	EXPECT_EQ(reduce(-3, 2500), -2);
	EXPECT_EQ(reduce(3, 5000), 2);
	EXPECT_EQ(reduce(1, 5000), 1);
	EXPECT_EQ(reduce(4, 1250), 4);
	EXPECT_EQ(reduce(4, 1251), 3);
	// Zero stays zero: there is no effect to keep alive.
	EXPECT_EQ(reduce(0, 5000), 0);
	EXPECT_EQ(resistedMagnitude(1, 5000, MagnitudeRounding::NEAREST_MINIMUM_ONE), 1);
}

TEST(ResistanceMathTest, MagnitudeNeverGrowsNeverFlipsSignAndIsSafeAtTheExtremes)
{
	for(const auto rounding : {MagnitudeRounding::TOWARD_ZERO, MagnitudeRounding::NEAREST, MagnitudeRounding::NEAREST_MINIMUM_ONE})
	{
		for(int64_t magnitude = -200; magnitude <= 200; ++magnitude)
			for(int32_t magic = 0; magic <= EFFECTIVE_CAP_BASIS_POINTS; magic += 125)
			{
				const auto result = resistedMagnitude(magnitude, magic, rounding);
				ASSERT_LE(std::abs(result), std::abs(magnitude));
				ASSERT_GE(result * magnitude, 0);
				ASSERT_EQ(resistedMagnitude(-magnitude, magic, rounding), -result);
			}
		EXPECT_EQ(resistedMagnitude(int64Max, 0, rounding), int64Max);
		EXPECT_EQ(resistedMagnitude(std::numeric_limits<int64_t>::min(), 0, rounding), std::numeric_limits<int64_t>::min());
		EXPECT_EQ(resistedMagnitude(std::numeric_limits<int64_t>::min(), 5000, rounding), std::numeric_limits<int64_t>::min() / 2);
		// Out-of-range Resistance is clamped rather than amplifying or inverting.
		EXPECT_EQ(resistedMagnitude(40, 9000, rounding), 20);
		EXPECT_EQ(resistedMagnitude(40, -9000, rounding), 40);
	}
	EXPECT_EQ(resistedMagnitude(int64Max, 5000, MagnitudeRounding::TOWARD_ZERO), int64Max / 2);
	EXPECT_EQ(resistedMagnitude(int64Max, 5000, MagnitudeRounding::NEAREST), int64Max / 2 + 1);
}

TEST(ResistanceMathTest, EachEffectKindAppliesExactlyOneRule)
{
	const EffectTerms original{4, -30};
	const auto apply = [&](EffectKind kind) { return resistedEffect(kind, original, 5000, MagnitudeRounding::TOWARD_ZERO); };

	EXPECT_EQ(apply(EffectKind::UNAFFECTED), original);
	EXPECT_EQ(apply(EffectKind::NUMERIC), (EffectTerms{4, -15}));
	EXPECT_EQ(apply(EffectKind::ON_OFF), (EffectTerms{2, -30}));

	// Damage over time: each tick is reduced like magical damage, rounded down; ticks are kept.
	EXPECT_EQ(resistedEffect(EffectKind::DAMAGE_OVER_TIME, {3, 101}, 2500, MagnitudeRounding::NEAREST), (EffectTerms{3, 75}));
	EXPECT_EQ(resistedEffect(EffectKind::DAMAGE_OVER_TIME, {3, 1}, 5000, MagnitudeRounding::NEAREST_MINIMUM_ONE), (EffectTerms{3, 0}));

	for(const auto kind : {EffectKind::UNAFFECTED, EffectKind::NUMERIC, EffectKind::ON_OFF, EffectKind::DAMAGE_OVER_TIME})
		EXPECT_EQ(resistedEffect(kind, original, 0, MagnitudeRounding::NEAREST_MINIMUM_ONE), original);
}
}
