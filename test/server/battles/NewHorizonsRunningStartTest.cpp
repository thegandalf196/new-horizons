/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/NewHorizonsRunningStart.h"
#include "../../../lib/pathfinder/TurnInfo.h"
#include "../../../lib/serializer/CMemorySerializer.h"

class RunningStartBattle : public HeroCommandFixture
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

TEST_F(RunningStartBattle, CaptureUsesFullQuarterStepsAndOnlyTheAttackingHero)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:gunnar")));
	const auto maximum = attackerSideHero->getTurnInfo(0)->getMovePointsLimitLand();
	ASSERT_GT(maximum, 0);
	for(const auto percent : {0, 24, 25, 49, 50, 74, 75, 99, 100})
	{
		attackerSideHero->setMovementPoints(maximum * percent / 100);
		SideInBattle captured(gameState().get());
		newHorizonsRunningStart::capture(captured, attackerSideHero, true);
		const auto expected = attackerSideHero->movementPointsRemaining() * 4 / maximum;
		EXPECT_EQ(captured.runningStartSpeed, expected);
		EXPECT_EQ(captured.runningStartInitiativePercent, expected * 5);
	}
	SideInBattle defending(gameState().get());
	newHorizonsRunningStart::capture(defending, attackerSideHero, false);
	EXPECT_EQ(defending.runningStartSpeed, 0);
	EXPECT_EQ(defending.runningStartInitiativePercent, 0);
}

TEST_F(RunningStartBattle, HeadStartSurvivesMovementChangeAndSaveThenExpiresAfterRoundOne)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:gunnar")));
	attackerSideHero->setMovementPoints(attackerSideHero->getTurnInfo(0)->getMovePointsLimitLand());
	startBattle();
	const auto & captured = battle()->getSide(BattleSide::ATTACKER);
	ASSERT_EQ(captured.runningStartSpeed, 4);
	ASSERT_EQ(captured.runningStartInitiativePercent, 20);
	CMemorySerializer codec;
	auto writable = captured;
	codec.oser & writable;
	SideInBattle restored(nullptr);
	codec.iser & restored;
	EXPECT_EQ(restored.runningStartSpeed, 4);
	EXPECT_EQ(restored.runningStartInitiativePercent, 20);
	// The shared stack list has no attacker-first ordering contract.
	const auto attackers = battle()->battleGetStacksIf([](const CStack * candidate)
		{ return candidate->unitSide() == BattleSide::ATTACKER && candidate->base; });
	ASSERT_FALSE(attackers.empty());
	auto * stack = attackers.front();
	ASSERT_EQ(stack->unitSide(), BattleSide::ATTACKER);
	ASSERT_EQ(battle()->battleGetRound(), 0);
	const auto baseline = stack->getMovementRange();
	attackerSideHero->setMovementPoints(0);
	beginCombat();
	ASSERT_EQ(battle()->battleGetRound(), 1);
	EXPECT_EQ(stack->getMovementRange(), baseline + 4);
	EXPECT_GE(stack->valOfBonuses(BonusType::STACKS_INITIATIVE), 20);
	auto * summoned = addStack(BattleSide::ATTACKER, CreatureID(0), BattleHex(leftHex), 1);
	EXPECT_GE(summoned->valOfBonuses(BonusType::STACKS_INITIATIVE), 20);
	BattleNextRound next;
	next.battleID = BattleID(0);
	gameHandler->sendAndApply(next);
	ASSERT_EQ(battle()->battleGetRound(), 2);
	EXPECT_EQ(stack->getMovementRange(), baseline);
	EXPECT_EQ(summoned->valOfBonuses(BonusType::STACKS_INITIATIVE), 0);
}
