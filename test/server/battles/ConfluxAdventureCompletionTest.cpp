/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"

class BrissaVictoryCompletion : public HeroCommandFixture,
	public testing::WithParamInterface<std::pair<EBattleResult, BattleSide>>
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		useRevisedOrders = true;
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	}
};

TEST_P(BrissaVictoryCompletion, SurvivingWinnerGainsPowerWhenOpponentRetreatsButOwnDefeatNeverPays)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:brissa")));
	attackerSideHero->level = 1;
	const auto keepAlive = gameState()->getMap().objects.at(attackerSideHero->id.getNum());
	ASSERT_EQ(keepAlive.get(), attackerSideHero);
	const auto before = attackerSideHero->getPrimSkillLevel(PrimarySkill::SPELL_POWER);
	const auto [outcome, winner] = GetParam();
	startBattle();
	beginCombat();
	auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
	gameHandler->queries->addQuery(query);
	if(outcome == EBattleResult::NORMAL)
		gameHandler->battles->cheatBattleVictory(battle()->sideToPlayer(winner));
	else
	{
		const auto losingSide = battle()->otherSide(winner);
		const auto losingPlayer = battle()->sideToPlayer(losingSide);
		for(int count = 0; count < 8 && battle()->battleActiveUnit()
			&& battle()->battleActiveUnit()->unitSide() != losingSide; ++count)
		{
			const auto * active = battle()->battleActiveUnit();
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
				battle()->battleGetActionController(active), BattleAction::makeDefend(active)));
		}
		ASSERT_NE(battle()->battleActiveUnit(), nullptr);
		ASSERT_EQ(battle()->battleActiveUnit()->unitSide(), losingSide);
		if(outcome == EBattleResult::SURRENDER)
		{
			const auto cost = battle()->battleGetSurrenderCost(losingPlayer);
			ASSERT_GE(cost, 0);
			gameHandler->giveResource(losingPlayer, EGameResID::GOLD, cost);
		}
		const auto action = outcome == EBattleResult::SURRENDER
			? BattleAction::makeSurrender(losingSide) : BattleAction::makeRetreat(losingSide);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), losingPlayer, action));
	}
	ASSERT_TRUE(query->result);
	for(const auto player : {PlayerColor(0), PlayerColor(1)})
	{
		auto dialog = gameHandler->queries->topQuery(player);
		if(dialog && dialog->getType() == QueryType::BattleDialog)
			ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
	}
	const int expected = winner == BattleSide::ATTACKER ? 1 : 0;
	EXPECT_EQ(attackerSideHero->getBattleTestedSpellPower(), expected);
	EXPECT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::SPELL_POWER), before + expected);
}

INSTANTIATE_TEST_SUITE_P(AllOutcomes, BrissaVictoryCompletion,
	testing::Values(std::pair{EBattleResult::NORMAL, BattleSide::ATTACKER},
		std::pair{EBattleResult::ESCAPE, BattleSide::ATTACKER},
		std::pair{EBattleResult::SURRENDER, BattleSide::ATTACKER},
		std::pair{EBattleResult::NORMAL, BattleSide::DEFENDER},
		std::pair{EBattleResult::ESCAPE, BattleSide::DEFENDER},
		std::pair{EBattleResult::SURRENDER, BattleSide::DEFENDER}));
