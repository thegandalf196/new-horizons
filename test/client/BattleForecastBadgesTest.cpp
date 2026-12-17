/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/battle/BattleForecastBadges.h"

TEST(BattleForecastBadges, ARangeReadsLowToHighAndOneNumberWhenTheEndsAgree)
{
	EXPECT_EQ(battleForecastBadges::text({0, 1}), "0-1");
	EXPECT_EQ(battleForecastBadges::text({3, 3}), "3");
	EXPECT_EQ(battleForecastBadges::text({0, 0}), "0");
	EXPECT_EQ(battleForecastBadges::text({-2, 0}), "0") << "No forecast reads below zero";
}

TEST(BattleForecastBadges, MeleeShowsTheRetaliationBadgeOnlyWhenARetaliationHurts)
{
	const auto answered = battleForecastBadges::melee({1, 1}, true, {0, 1});
	EXPECT_EQ(answered.kills, "1");
	EXPECT_EQ(answered.losses, "0-1");
	const auto harmless = battleForecastBadges::melee({1, 1}, true, {0, 0});
	EXPECT_EQ(harmless.losses, "0") << "A retaliation that kills nobody still shows its zero";
	const auto unanswered = battleForecastBadges::melee({2, 4}, false, {0, 0});
	EXPECT_EQ(unanswered.kills, "2-4");
	EXPECT_FALSE(unanswered.losses);
}

TEST(BattleForecastBadges, AShotCarriesOnlyTheKillsBadge)
{
	const auto badges = battleForecastBadges::shot({0, 0});
	EXPECT_EQ(badges.kills, "0");
	EXPECT_FALSE(badges.losses);
}

TEST(BattleForecastBadges, ASpellMarksOnlyTheStacksItHurts)
{
	EXPECT_EQ(battleForecastBadges::spellHit(-120, -3), "3");
	EXPECT_EQ(battleForecastBadges::spellHit(-5, 0), "0");
	EXPECT_FALSE(battleForecastBadges::spellHit(0, 0)) << "An immune stack takes nothing and has no badge";
	EXPECT_FALSE(battleForecastBadges::spellHit(40, 0)) << "Healing is no casualty";
}

TEST(BattleForecastBadges, BadgesBelongToOneHexAndOneActingStack)
{
	battleForecastBadges::State state;
	EXPECT_FALSE(state.current(-1, UINT32_MAX)) << "No badge, nothing to draw";
	state.hex = 40;
	state.actor = 7;
	state.stacks.emplace_back(3, "2");
	EXPECT_TRUE(state.current(40, 7));
	EXPECT_FALSE(state.current(41, 7));
	EXPECT_FALSE(state.current(40, 8));
}
