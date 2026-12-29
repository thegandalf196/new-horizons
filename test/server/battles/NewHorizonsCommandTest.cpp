/*
 * NewHorizonsCommandTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"

#include "HistoricalOrderFixture.h"

#include "../../../lib/battle/HeroCommandRules.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"

namespace
{
struct CommandRankCase
{
	int rank;
	int pressPercent;
	int focusFirePercent;
};

class NewHorizonsCommandTest : public HistoricalOrderFixture,
	public ::testing::WithParamInterface<CommandRankCase>
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	SecondarySkill command() const
	{
		const int decoded = SecondarySkill::decode("new-horizons:command");
		EXPECT_GE(decoded, 0);
		return SecondarySkill(decoded);
	}

	void prepareRank(int rank, int attack)
	{
		startGame();
		attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, attack, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setSecSkillLevel(command(), rank, ChangeValueMode::ABSOLUTE);
		ASSERT_EQ(attackerSideHero->getPerkSkillRank("new-horizons:command"), rank);
		startBattle();
		beginCombat();
		// Only count lines from the accepted Order or rejected click below.
		server.battleLogLines.clear();
	}
};
}

TEST_P(NewHorizonsCommandTest, ScalesOnlyTheAttributeDerivedPartOfOrderFormulas)
{
	// Press the Attack is 10 and the hero's Attack: 20 here, times 110/120/130% with the rank.
	prepareRank(GetParam().rank, 20);
	const auto & rules = battle()->getHeroCommandRules();
	EXPECT_EQ(heroCommands::coefficient(heroCommands::percentFormula(rules, HeroCommand::PRESS_THE_ATTACK),
		*attackerSideHero), GetParam().pressPercent);
	JsonNode fixed = heroCommands::percentFormula(rules, HeroCommand::PRESS_THE_ATTACK);
	fixed["attack"].Integer() = 0;
	EXPECT_EQ(heroCommands::coefficient(fixed, *attackerSideHero), 10);
}

TEST_P(NewHorizonsCommandTest, AuthoritativeFocusFireStateUsesTheRankedCoefficient)
{
	prepareRank(GetParam().rank, 10);
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(70), 100);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(77), 100);
	ASSERT_TRUE(battle()->battleCanShoot(shooter, target->getPosition()));

	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE,
			target->unitId())));
	const auto state = battle()->battleGetFocusFireState(BattleSide::ATTACKER);
	ASSERT_TRUE(state);
	EXPECT_EQ(state->rangedDamagePercent, GetParam().focusFirePercent);
	ASSERT_EQ(server.battleLogLines.size(), 1);
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("Focus Fire! Target: Angels"));
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("Attacks on it deal " + std::to_string(GetParam().focusFirePercent) + "% more damage this round."));
	EXPECT_THAT(server.battleLogLines.front(), ::testing::Not(::testing::HasSubstr("New Horizons:")));
}

TEST_F(NewHorizonsCommandTest, AcceptedOrderWritesOneAuthoritativeHeroAndScopeLine)
{
	prepareRank(MasteryLevel::BASIC, 50);
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));

	ASSERT_EQ(server.battleLogLines.size(), 1);
	EXPECT_THAT(server.battleLogLines.front(), ::testing::StartsWith("Orrin: Press the Attack!"));
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("Melee attacks deal"));
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("the army takes 10% more physical damage."));
}

TEST_F(NewHorizonsCommandTest, RejectedAndStaleOrderClicksWriteNoAuthoritativeLine)
{
	prepareRank(MasteryLevel::BASIC, 50);
	const auto invalid = BattleAction::makeHeroCommand(BattleSide::ATTACKER,
		static_cast<HeroCommand>(127));
	ASSERT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), invalid));
	EXPECT_TRUE(server.battleLogLines.empty());

	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	ASSERT_EQ(server.battleLogLines.size(), 1);
	// This stale second click is rejected by the round action budget and must not
	// forge another accepted-Order line on any client.
	ASSERT_FALSE(issue(HeroCommand::HOLD_THE_LINE));
	ASSERT_EQ(server.battleLogLines.size(), 1);
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("Press the Attack!"));
}

TEST_F(NewHorizonsCommandTest, RanksNeverIncreaseLeadershipOrLeadershipCapacity)
{
	startGame();
	const auto before = attackerSideHero->getLeadershipCapacity();
	ASSERT_TRUE(before);
	const auto leadershipBefore = attackerSideHero->valOfBonuses(BonusType::LEADERSHIP);

	for(const int rank : {MasteryLevel::BASIC, MasteryLevel::ADVANCED, MasteryLevel::EXPERT})
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(command(), rank, ChangeValueMode::ABSOLUTE);
		const auto after = attackerSideHero->getLeadershipCapacity();
		ASSERT_TRUE(after);
		EXPECT_EQ(after->capacity, before->capacity);
		EXPECT_EQ(after->used, before->used);
		EXPECT_EQ(after->movementPercent, before->movementPercent);
		EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::LEADERSHIP), leadershipBefore);
	}
}

TEST_F(NewHorizonsCommandTest, SecondWindScalesOnlyItsAttributePart)
{
	prepareRank(0, 10);
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 10, ChangeValueMode::ABSOLUTE);
	const auto & formula = heroCommands::percentFormula(battle()->getHeroCommandRules(), HeroCommand::SECOND_WIND);
	for(const int rank : {0, static_cast<int>(MasteryLevel::BASIC),
		static_cast<int>(MasteryLevel::ADVANCED), static_cast<int>(MasteryLevel::EXPERT)})
	{
		SCOPED_TRACE(rank);
		attackerSideHero->setSecSkillLevel(command(), rank, ChangeValueMode::ABSOLUTE);
		EXPECT_EQ(heroCommands::coefficient(formula, *attackerSideHero), 60 + 2 * rank);
	}
}

INSTANTIATE_TEST_SUITE_P(NoneBasicAdvancedExpert, NewHorizonsCommandTest,
	::testing::Values(
		CommandRankCase{0, 30, 40},
		CommandRankCase{MasteryLevel::BASIC, 32, 43},
		CommandRankCase{MasteryLevel::ADVANCED, 34, 46},
		CommandRankCase{MasteryLevel::EXPERT, 36, 49}));
