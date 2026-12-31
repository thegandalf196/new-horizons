/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/callback/HeroLevelDraws.h"
#include <set>

using heroLevelDraws::Kind;

// Saved matches rely on these numbers: a change here changes what their heroes are offered.
TEST(HeroLevelDraws, TheNumbersAreFixed)
{
	EXPECT_EQ(heroLevelDraws::seed(0, Kind::STREAM, HeroTypeID(0), 0), 717750888);
	EXPECT_EQ(heroLevelDraws::seed(196, Kind::SKILL_OFFER, HeroTypeID(12), 2), 1170468146);
	EXPECT_EQ(heroLevelDraws::seed(-7, Kind::ATTRIBUTES, HeroTypeID(155), 40), 142488095);
}

TEST(HeroLevelDraws, MatchKindHeroAndLevelEachGiveTheirOwnNumber)
{
	std::set<int32_t> seen;
	size_t draws = 0;
	for(const int match : {1, 2, 196})
		for(const auto kind : {Kind::STREAM, Kind::SKILL_OFFER, Kind::ATTRIBUTES})
			for(int hero = 0; hero < 40; ++hero)
				for(int level = 0; level < 40; ++level, ++draws)
				{
					const auto seed = heroLevelDraws::seed(match, kind, HeroTypeID(hero), level);
					EXPECT_GE(seed, 0);
					seen.insert(seed);
				}
	// 14400 draws out of 2^31 numbers: a chance meeting or two is no fault.
	EXPECT_GE(seen.size() + 2, draws);
}
