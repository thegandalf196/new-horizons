/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/PrimaryByLevel.h"
#include "../../lib/entities/hero/NewHorizonsPrimaryGrowth.h"
#include "../../lib/callback/HeroLevelDraws.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/spells/SpellCostDiscount.h"
#include <numeric>

namespace primaryByLevelTest
{

using newHorizonsHeroes::PrimaryByLevel;
using newHorizonsHeroes::rolledPrimaryPoint;
using Points = std::array<int, GameConstants::PRIMARY_SKILLS>;

namespace
{
JsonNode row(int step, const Points & points)
{
	JsonNode result;
	result["levelStep"].Integer() = step;
	for(const int value : points)
		result["primaryPerStep"].Vector().emplace_back(value);
	return result;
}
}

TEST(PrimaryByLevel, CountsWholeStepsOfTheLevel)
{
	const auto rule = newHorizonsHeroes::parsePrimaryByLevel(row(6, {0, 0, 1, 1}));
	EXPECT_EQ(rule.at(0), Points{});
	EXPECT_EQ(rule.at(5), Points{});
	EXPECT_EQ(rule.at(6), (Points{0, 0, 1, 1}));
	EXPECT_EQ(rule.at(17), (Points{0, 0, 2, 2}));
	EXPECT_EQ(rule.gainText(), "+1 Spell Power and +1 Knowledge");
	EXPECT_EQ((PrimaryByLevel{10, {1, 1, 1, 1}}.gainText()), "+1 to all four Attributes");
}

TEST(PrimaryByLevel, RefusesMalformedRows)
{
	EXPECT_THROW(newHorizonsHeroes::parsePrimaryByLevel(row(0, {0, 0, 1, 1})), std::runtime_error);
	EXPECT_THROW(newHorizonsHeroes::parsePrimaryByLevel(row(4, {0, 0, -1, 1})), std::runtime_error);
	auto extra = row(4, {0, 0, 1, 0});
	extra["unknown"].Integer() = 1;
	EXPECT_THROW(newHorizonsHeroes::parsePrimaryByLevel(extra), std::runtime_error);
	auto shorter = row(4, {0, 0, 1, 0});
	shorter["primaryPerStep"].Vector().pop_back();
	EXPECT_THROW(newHorizonsHeroes::parsePrimaryByLevel(shorter), std::runtime_error);
}

TEST(RolledPrimaryPoint, EverySeedGivesOnePointByItsShareOfThePercentages)
{
	const Points percentages{15, 25, 25, 35};
	Points counted{};
	for(int seed = 0; seed < 100; ++seed)
	{
		const auto gains = rolledPrimaryPoint(percentages, seed);
		EXPECT_EQ(std::accumulate(gains.begin(), gains.end(), 0), 1);
		for(size_t i = 0; i < counted.size(); ++i)
			counted[i] += gains[i];
	}
	EXPECT_EQ(counted, percentages);
}

TEST(RolledPrimaryPoint, LevelDrawsOfManyMatchesFollowThePercentages)
{
	const Points percentages{45, 35, 10, 10};
	Points counted{};
	constexpr int MATCHES = 1000;
	constexpr int LEVELS = 20;
	for(int match = 0; match < MATCHES; ++match)
		for(int level = 2; level < 2 + LEVELS; ++level)
		{
			const auto gains = rolledPrimaryPoint(percentages,
				heroLevelDraws::seed(match, heroLevelDraws::Kind::ATTRIBUTES, HeroTypeID(12), level));
			for(size_t i = 0; i < counted.size(); ++i)
				counted[i] += gains[i];
		}
	for(size_t i = 0; i < counted.size(); ++i)
		EXPECT_NEAR(100.0 * counted[i] / (MATCHES * LEVELS), percentages[i], 1.5);
}

TEST(SpellCostDiscount, RoundsToTheNearestButAlwaysTakesOnePointOffACostOfThreeOrMore)
{
	using spellCostDiscount::apply;
	EXPECT_EQ(apply(10, 85), 9); // 8.5
	EXPECT_EQ(apply(10, 80), 8);
	EXPECT_EQ(apply(3, 95), 2);
	EXPECT_EQ(apply(2, 90), 2);
	EXPECT_EQ(apply(2, 50), 1);
	EXPECT_EQ(apply(1, 10), 1);
	EXPECT_EQ(apply(0, 50), 0);
	EXPECT_EQ(apply(5, 100), 5);
	EXPECT_EQ(apply(4, 125), 5);
}
}
