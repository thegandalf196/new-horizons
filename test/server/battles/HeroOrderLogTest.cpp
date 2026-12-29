/*
 * HeroOrderLogTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../server/battles/HeroOrderLog.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/texts/MetaString.h"

TEST(HeroOrderLogNames, EveryStanceAndOrderHasItsName)
{
	for(const auto & [command, name] : std::vector<std::pair<HeroCommand, const char *>>{
		{HeroCommand::HOLD_THE_LINE, "Hold the Line"}, {HeroCommand::PRESS_THE_ATTACK, "Press the Attack"},
		{HeroCommand::SPREAD_OUT, "Spread Out"}, {HeroCommand::VOLLEY, "Volley"},
		{HeroCommand::SECOND_WIND, "Second Wind"}, {HeroCommand::FOCUS_FIRE, "Focus Fire"},
		{HeroCommand::FEINT, "Feint"}, {HeroCommand::STAND_READY, "Stand Ready"}})
		EXPECT_STREQ(heroOrderDisplayName(command), name);
}

class HeroOrderLogTest : public HeroCommandFixture
{
protected:
	/// The one log line of the command, as issued.
	std::string logOf(HeroCommand command, const battle::Unit * target = nullptr)
	{
		server.battleLogLines.clear();
		EXPECT_TRUE(issue(command, target));
		EXPECT_EQ(server.battleLogLines.size(), 1u);
		return server.battleLogLines.empty() ? std::string() : server.battleLogLines.front();
	}
};

TEST_F(HeroOrderLogTest, AStanceNamesItsValueAndItsPrice)
{
	ASSERT_NO_FATAL_FAILURE(prepareCommands());
	const auto values = battle()->battleGetCommandValues(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK);
	ASSERT_TRUE(values);
	ASSERT_GT(values->percent, 0);
	ASSERT_GT(values->pricePercent, 0);
	const auto log = logOf(HeroCommand::PRESS_THE_ATTACK);
	EXPECT_THAT(log, ::testing::HasSubstr("Press the Attack!"));
	EXPECT_THAT(log, ::testing::HasSubstr("Melee attacks deal " + std::to_string(values->percent) + "% more damage"));
	EXPECT_THAT(log, ::testing::HasSubstr("the army takes " + std::to_string(values->pricePercent) + "% more physical damage"));
	EXPECT_THAT(log, ::testing::Not(::testing::HasSubstr("Target:")));
}

TEST_F(HeroOrderLogTest, AnOrderNamesItsTargetAndItsValue)
{
	startGame();
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 7, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 5, ChangeValueMode::ABSOLUTE);
	startBattle();
	beginCombat();
	const auto log = logOf(HeroCommand::FEINT, battle()->battleActiveUnit());
	EXPECT_THAT(log, ::testing::HasSubstr("Feint! Target:"));
	EXPECT_THAT(log, ::testing::HasSubstr("Its attacks are not retaliated and deal 12% more damage this round."));
}
