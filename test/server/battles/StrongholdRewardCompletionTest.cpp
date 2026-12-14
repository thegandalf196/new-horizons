/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CPlayerState.h"
#include "../../../server/battles/StrongholdVictoryRewards.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"

class StrongholdRewardCompletion : public HeroCommandFixture,
	public testing::WithParamInterface<std::pair<EBattleResult, BattleSide>>
{
protected:
	void mapLoaded(CMap * map) override
	{
		useRevisedOrders = true;
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	}
	void finish()
	{
		const auto [result, winner] = GetParam();
		auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
		gameHandler->queries->addQuery(query);
		if(result == EBattleResult::NORMAL)
			gameHandler->battles->cheatBattleVictory(battle()->sideToPlayer(winner));
		else
		{
			const auto loser = battle()->otherSide(winner);
			const auto player = battle()->sideToPlayer(loser);
			for(int count = 0; count < 16 && battle()->battleActiveUnit()
				&& battle()->battleActiveUnit()->unitSide() != loser; ++count)
			{
				const auto * unit = battle()->battleActiveUnit();
				ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
					battle()->battleGetActionController(unit), BattleAction::makeDefend(unit)));
			}
			ASSERT_NE(battle()->battleActiveUnit(), nullptr);
			ASSERT_EQ(battle()->battleActiveUnit()->unitSide(), loser);
			if(result == EBattleResult::SURRENDER)
			{
				const auto cost = battle()->battleGetSurrenderCost(player);
				ASSERT_GE(cost, 0);
				gameHandler->giveResource(player, EGameResID::GOLD, cost);
			}
			const auto action = result == EBattleResult::SURRENDER
				? BattleAction::makeSurrender(loser) : BattleAction::makeRetreat(loser);
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), player, action));
		}
		ASSERT_TRUE(query->result);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			auto dialog = gameHandler->queries->topQuery(player);
			if(dialog && dialog->getType() == QueryType::BattleDialog)
				ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
		}
	}
};

TEST_P(StrongholdRewardCompletion, MomentumRefreshesAfterVictoryAndIsConsumedByOwnLossOrRetreat)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:gundula")));
	attackerSideHero->level = 2;
	const auto retainedHero = gameState()->getMap().objects.at(attackerSideHero->id.getNum());
	ASSERT_EQ(retainedHero.get(), attackerSideHero);
	newHorizonsStrongholdCombat::grantVictoryRewards(*gameHandler, attackerSideHero, 0);
	ASSERT_EQ(attackerSideHero->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE), 55);
	startBattle();
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(finish());
	const bool won = GetParam().second == BattleSide::ATTACKER;
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE), won ? 55 : 0);
	int pending = 0;
	for(const auto & bonus : attackerSideHero->getExportedBonusList())
		if(bonus->type == BonusType::GENERAL_DAMAGE_PREMY_PERMILLE && bonus->stacking == "victorsMomentum")
			++pending;
	EXPECT_EQ(pending, won ? 1 : 0);
}

TEST_P(StrongholdRewardCompletion, SpoilsPayOnlyRecordedOriginalEnemyKillsAndOnlyToTheWinner)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:saurug")));
	attackerSideHero->level = 1;
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), CreatureID(0), 1));
	const auto before = gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::GEMS];
	startBattle();
	beginCombat();
	const CStack * source = nullptr;
	const CStack * target = nullptr;
	for(const auto * unit : battle()->battleGetAllStacks())
	{
		if(unit->unitSide() == BattleSide::ATTACKER && unit->base) source = unit;
		if(unit->unitSide() == BattleSide::DEFENDER && unit->base) target = unit;
	}
	ASSERT_TRUE(source && target);
	BattleStackAttacked hit;
	hit.attackerID = source->unitId();
	hit.stackAttacked = target->unitId();
	hit.damageAmount = target->getAvailableHealth();
	CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), target->acquireState(), battle::DamageKind::UNCLASSIFIED, false, false);
	StacksInjured injury;
	injury.battleID = battle()->getBattleID();
	injury.stacks.push_back(hit);
	gameHandler->sendAndApply(injury);
	ASSERT_NO_FATAL_FAILURE(finish());
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::GEMS],
		before + (GetParam().second == BattleSide::ATTACKER ? 1 : 0));
}

INSTANTIATE_TEST_SUITE_P(AllResults, StrongholdRewardCompletion,
	testing::Values(std::pair{EBattleResult::NORMAL, BattleSide::ATTACKER},
		std::pair{EBattleResult::ESCAPE, BattleSide::ATTACKER},
		std::pair{EBattleResult::SURRENDER, BattleSide::ATTACKER},
		std::pair{EBattleResult::NORMAL, BattleSide::DEFENDER},
		std::pair{EBattleResult::ESCAPE, BattleSide::DEFENDER},
		std::pair{EBattleResult::SURRENDER, BattleSide::DEFENDER}));
