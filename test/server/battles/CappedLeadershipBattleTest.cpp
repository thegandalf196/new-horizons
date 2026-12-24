/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Capped Leadership: creatures over a stack's limit wait outside the battle and share the army's fate.
#include "StdInc.h"
#include "BattleTestFixture.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../server/CGameHandler.h"
#include "../../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/army/CStackInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"

namespace
{
namespace hard = newHorizonsHeroes::hardLeadership;

class CappedLeadershipBattleTest : public BattleTestFixture
{
protected:
	static constexpr int EXTRA = 50;
	const CreatureID pikeman = creatureByName("core:pikeman");
	const CreatureID angel = creatureByName("core:angel");

	void start(LeadershipMode mode)
	{
		startGame();
		gameState()->leadershipMode = mode;
	}

	int limit(const CGHeroInstance * hero, CreatureID creature) const
	{
		return static_cast<int>(hard::maximum(*hero, creature, hard::slotsOf(*hero)));
	}

	/// Leaves the hero this much effective Leadership.
	void lead(CGHeroInstance * hero, int64_t leadership)
	{
		const auto now = newHorizonsHeroes::leadershipHeroReadout(*hero).effectiveLeadership;
		hero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::LEADERSHIP,
			BonusSource::OTHER, static_cast<int>(leadership - now), BonusSourceID()));
	}

	const CStack * unit(BattleSide side, int slot) const
	{
		for(const auto * stack : battle()->getStacksIf([](const CStack *) { return true; }))
			if(stack->unitSide() == side && stack->unitSlot() == SlotID(slot))
				return stack;
		return nullptr;
	}

	/// Pikemen over the limit in the first slot. Returns the limit.
	int overLimit(CGHeroInstance * hero)
	{
		hero->clearSlots();
		hero->setCreature(SlotID(0), pikeman, 1);
		const int maximum = limit(hero, pikeman);
		hero->setCreature(SlotID(0), pikeman, maximum + EXTRA);
		return maximum;
	}

	std::shared_ptr<CBattleQuery> fight()
	{
		startBattle();
		beginCombat();
		auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
		gameHandler->queries->addQuery(query);
		return query;
	}

	void acceptResult()
	{
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			const auto dialog = gameHandler->queries->topQuery(player);
			if(dialog && dialog->getType() == QueryType::BattleDialog)
				ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
		}
	}

	void leave(bool surrender)
	{
		for(int turns = 0; turns < 8 && battle()->battleActiveUnit()
			&& battle()->battleActiveUnit()->unitSide() != BattleSide::ATTACKER; ++turns)
		{
			const auto * active = battle()->battleActiveUnit();
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
				battle()->battleGetActionController(active), BattleAction::makeDefend(active)));
		}
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
			surrender ? BattleAction::makeSurrender(BattleSide::ATTACKER) : BattleAction::makeRetreat(BattleSide::ATTACKER)));
	}

	/// The army leaves the battle; everybody outside it shares the fate of the fighters.
	void leaveWithWaitingTroops(bool surrender)
	{
		start(LeadershipMode::HARD);
		const int maximum = overLimit(attackerSideHero);
		const auto keepAlive = gameState()->getMap().objects.at(attackerSideHero->id.getNum());
		const auto query = fight();
		const auto divisor = LIBRARY->engineSettings()->getDouble(EGameSettings::COMBAT_SURRENDER_COST_DIVISOR);
		const int cost = battle()->battleGetSurrenderCost(PlayerColor(0));
		EXPECT_EQ(cost, static_cast<int>((maximum + EXTRA) * pikeman.toCreature()->getRecruitCost(EGameResID::GOLD) / divisor));
		gameHandler->giveResource(PlayerColor(0), EGameResID::GOLD, cost);
		ASSERT_NO_FATAL_FAILURE(leave(surrender));
		ASSERT_NO_FATAL_FAILURE(acceptResult());
		if(surrender)
			EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), maximum + EXTRA);
		else
			EXPECT_LE(attackerSideHero->getStackCount(SlotID(0)), 1);
	}
};
}

TEST_F(CappedLeadershipBattleTest, OnlyCreaturesWithinTheLimitEnterTheBattle)
{
	start(LeadershipMode::HARD);
	const int maximum = overLimit(attackerSideHero);
	ASSERT_GT(maximum, 5);
	EXPECT_EQ(attackerSideHero->getArmyStrength(), static_cast<ui64>(maximum) * pikeman.toCreature()->getAIValue());
	startBattle();
	ASSERT_NE(unit(BattleSide::ATTACKER, 0), nullptr);
	EXPECT_EQ(unit(BattleSide::ATTACKER, 0)->getCount(), maximum);
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), maximum + EXTRA) << "The army keeps every creature";
}

TEST_F(CappedLeadershipBattleTest, OtherModesSendEverybody)
{
	start(LeadershipMode::HARD);
	const int maximum = overLimit(attackerSideHero);
	for(const auto mode : {LeadershipMode::NO, LeadershipMode::SOFT})
	{
		gameState()->leadershipMode = mode;
		EXPECT_EQ(attackerSideHero->getArmyStrength(), static_cast<ui64>(maximum + EXTRA) * pikeman.toCreature()->getAIValue());
	}
	startBattle();
	EXPECT_EQ(unit(BattleSide::ATTACKER, 0)->getCount(), maximum + EXTRA);
}

TEST_F(CappedLeadershipBattleTest, AStackTheHeroCannotCommandStaysOutside)
{
	start(LeadershipMode::HARD);
	attackerSideHero->clearSlots();
	attackerSideHero->setCreature(SlotID(0), angel, 2);
	attackerSideHero->setCreature(SlotID(3), pikeman, 1);
	lead(attackerSideHero, attackerSideHero->compiledLeadership()->requirement(angel) - 1);
	ASSERT_EQ(limit(attackerSideHero, angel), 0);
	ASSERT_GE(limit(attackerSideHero, pikeman), 1);
	const auto query = fight();
	EXPECT_EQ(unit(BattleSide::ATTACKER, 0), nullptr);
	ASSERT_NE(unit(BattleSide::ATTACKER, 3), nullptr);
	gameHandler->battles->cheatBattleVictory(PlayerColor(0));
	ASSERT_NO_FATAL_FAILURE(acceptResult());
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), 2);
}

TEST_F(CappedLeadershipBattleTest, AHeroWhoCanCommandNobodyStillFieldsOneOfEachStack)
{
	start(LeadershipMode::HARD);
	attackerSideHero->clearSlots();
	attackerSideHero->setCreature(SlotID(0), angel, 2);
	attackerSideHero->setCreature(SlotID(1), angel, 5);
	lead(attackerSideHero, 1);
	ASSERT_EQ(limit(attackerSideHero, angel), 0);
	startBattle();
	for(const int slot : {0, 1})
	{
		ASSERT_NE(unit(BattleSide::ATTACKER, slot), nullptr);
		EXPECT_EQ(unit(BattleSide::ATTACKER, slot)->getCount(), 1);
	}
}

TEST_F(CappedLeadershipBattleTest, AfterAVictoryTheOthersRejoinAndLossesComeOnlyFromThoseWhoFought)
{
	start(LeadershipMode::HARD);
	const int maximum = overLimit(attackerSideHero);
	const auto query = fight();
	auto * stack = const_cast<CStack *>(unit(BattleSide::ATTACKER, 0));
	int64_t damage = 4LL * stack->getMaxHealth();
	stack->damage(damage);
	ASSERT_EQ(stack->getCount(), maximum - 4);
	gameHandler->battles->cheatBattleVictory(PlayerColor(0));
	ASSERT_TRUE(query->result);
	EXPECT_EQ(query->result->casualties[BattleSide::ATTACKER][pikeman], 4);
	ASSERT_NO_FATAL_FAILURE(acceptResult());
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), maximum + EXTRA - 4);
}

TEST_F(CappedLeadershipBattleTest, AVictoryThatCostsEveryFighterLeavesTheOthers)
{
	start(LeadershipMode::HARD);
	const int maximum = overLimit(attackerSideHero);
	attackerSideHero->setCreature(SlotID(1), pikeman, 1);
	const auto query = fight();
	auto * stack = const_cast<CStack *>(unit(BattleSide::ATTACKER, 0));
	int64_t damage = static_cast<int64_t>(maximum) * stack->getMaxHealth();
	stack->damage(damage);
	ASSERT_FALSE(stack->alive());
	gameHandler->battles->cheatBattleVictory(PlayerColor(0));
	ASSERT_NO_FATAL_FAILURE(acceptResult());
	EXPECT_EQ(attackerSideHero->getStackCount(SlotID(0)), EXTRA);
}

TEST_F(CappedLeadershipBattleTest, TheWinnerIsPaidOnlyForThoseWhoFought)
{
	start(LeadershipMode::HARD);
	const int maximum = overLimit(defenderSideHero);
	const auto loser = defenderSideHero->id;
	const auto query = fight();
	gameHandler->battles->cheatBattleVictory(PlayerColor(0));
	ASSERT_TRUE(query->result);
	EXPECT_EQ(query->result->casualties[BattleSide::DEFENDER][pikeman], maximum);
	ASSERT_NO_FATAL_FAILURE(acceptResult());
	EXPECT_EQ(gameState()->getHero(loser), nullptr);
}

TEST_F(CappedLeadershipBattleTest, ADefeatTakesTheOthersToo)
{
	start(LeadershipMode::HARD);
	overLimit(attackerSideHero);
	const auto keepAlive = gameState()->getMap().objects.at(attackerSideHero->id.getNum());
	const auto query = fight();
	gameHandler->battles->cheatBattleVictory(PlayerColor(1));
	ASSERT_NO_FATAL_FAILURE(acceptResult());
	EXPECT_EQ(attackerSideHero->stacksCount(), 0);
	EXPECT_EQ(gameState()->getHero(attackerSideHero->id), nullptr);
}

TEST_F(CappedLeadershipBattleTest, SurrenderKeepsAndPaysForTheOthers)
{
	leaveWithWaitingTroops(true);
}

TEST_F(CappedLeadershipBattleTest, RetreatLosesTheOthers)
{
	leaveWithWaitingTroops(false);
}
