/*
 * HeroOrderTargetRejectionTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later; see license.txt file in main folder
 */
#include "StdInc.h"
#include "HistoricalOrderFixture.h"

#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/texts/CGeneralTextHandler.h"

class HeroOrderTargetRejectionTest : public HistoricalOrderFixture
{
protected:
	using Reason = heroCommands::TargetRejection;
	CStack * first = nullptr;
	CStack * second = nullptr;
	CStack * enemy = nullptr;

	void prepareTargets()
	{
		startGame();
		startBattle();
		BattleUnitsChanged changes;
		changes.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			changes.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(changes);
		first = addStack(BattleSide::ATTACKER, creatureByName("core:archangel"), BattleHex(70), 10);
		second = addStack(BattleSide::ATTACKER, creatureByName("core:archangel"), BattleHex(72), 10);
		enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(93), 10);
		beginCombat();
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = first->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
	}

	Reason reason(HeroCommand command, std::vector<uint32_t> ids)
	{
		return battle()->battleGetHeroOrderTargetRejection(BattleSide::ATTACKER, command, ids);
	}

	void expectReason(HeroCommand command, std::vector<uint32_t> ids, Reason expected)
	{
		EXPECT_EQ(reason(command, ids), expected);
		EXPECT_EQ(battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, command, ids).has_value(),
			expected == Reason::NONE);
	}

	std::vector<std::byte> randomState()
	{
		CMemorySerializer writer;
		gameHandler->randomizer->serialize(writer.oser);
		return writer.extractBuffer();
	}
};

TEST_F(HeroOrderTargetRejectionTest, OrdersForAnOwnStackTakeExactlyOneAndStancesNone)
{
	prepareTargets();
	for(const auto command : {HeroCommand::FEINT, HeroCommand::STAND_READY})
	{
		expectReason(command, {first->unitId()}, Reason::NONE);
		expectReason(command, {second->unitId()}, Reason::NONE);
		expectReason(command, {}, Reason::TARGET_COUNT);
		expectReason(command, {first->unitId(), second->unitId()}, Reason::TARGET_COUNT);
		expectReason(command, {enemy->unitId()}, Reason::FRIENDLY_REQUIRED);
	}
	for(const auto command : heroCommands::STANCES)
	{
		expectReason(command, {}, Reason::NONE);
		expectReason(command, {first->unitId()}, Reason::TARGET_COUNT);
	}
}

TEST_F(HeroOrderTargetRejectionTest, OwnTargetsMustBeOrdinaryLivingStacks)
{
	prepareTargets();
	expectReason(HeroCommand::FEINT, {std::numeric_limits<uint32_t>::max()}, Reason::NO_STACK);
	second->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::SIEGE_WEAPON, BonusSource::OTHER, 1, BonusSourceID()));
	expectReason(HeroCommand::FEINT, {second->unitId()}, Reason::ORDINARY_REQUIRED);

	auto dead = first->acquireState();
	int64_t damage = dead->getAvailableHealth();
	dead->damage(damage);
	BattleUnitsChanged killed;
	killed.battleID = BattleID(0);
	killed.changedStacks.emplace_back(first->unitId(), UnitChanges::EOperation::UPDATE);
	killed.changedStacks.back().data = dead->save();
	killed.changedStacks.back().healthDelta = -damage;
	gameHandler->sendAndApply(killed);
	expectReason(HeroCommand::FEINT, {first->unitId()}, Reason::NOT_LIVING);
}

TEST_F(HeroOrderTargetRejectionTest, SecondWindRestsForARoundOnTheSameStack)
{
	prepareTargets();
	second->movedThisRound = true;
	ASSERT_TRUE(issue(HeroCommand::SECOND_WIND, second));
	advanceRound();
	first->movedThisRound = true;
	second->movedThisRound = true;
	expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::RECENT_SECOND_WIND);
	expectReason(HeroCommand::SECOND_WIND, {first->unitId()}, Reason::NONE);
	advanceRound();
	second->movedThisRound = true;
	expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::NONE);
}

TEST_F(HeroOrderTargetRejectionTest, SecondWindUsesExistingMovedDefendAndWaitRules)
{
	prepareTargets();
	expectReason(HeroCommand::SECOND_WIND, {enemy->unitId()}, Reason::FRIENDLY_REQUIRED);
	expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::ACTIVATION_UNSPENT);
	second->waiting = true;
	second->waitedThisTurn = true;
	expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::ACTIVATION_UNSPENT);
	second->waiting = false;
	second->movedThisRound = true;
	expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::NONE);
	second->movedThisRound = false;
	second->defending = true;
	expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::NONE);
	second->defending = false;
	expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::ACTIVATION_UNSPENT);
}

TEST_F(HeroOrderTargetRejectionTest, FocusFireNeedsAnEnemyAndAnyOrdinaryStackMayFollowIt)
{
	prepareTargets();
	expectReason(HeroCommand::FOCUS_FIRE, {second->unitId()}, Reason::ENEMY_REQUIRED);
	expectReason(HeroCommand::FOCUS_FIRE, {}, Reason::TARGET_COUNT);
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::NONE);
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(120), 10);
	shooter->shots.use(shooter->shots.available());
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::NONE);
	for(auto * stack : {first, second, shooter})
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::SIEGE_WEAPON, BonusSource::OTHER, 1, BonusSourceID()));
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::NO_FOCUS_RECIPIENT);
}

TEST_F(HeroOrderTargetRejectionTest, NoOrderWithoutAHeroAnActionOrTheRightSide)
{
	prepareTargets();
	for(const auto side : {BattleSide::NONE, static_cast<BattleSide>(127), BattleSide::DEFENDER})
		EXPECT_EQ(battle()->battleGetHeroOrderTargetRejection(side, HeroCommand::FEINT,
			{first->unitId()}), Reason::UNAVAILABLE);
	expectReason(HeroCommand::NONE, {}, Reason::UNAVAILABLE);
	for(const auto retired : {HeroCommand::CHARGE, HeroCommand::RIPOSTE, HeroCommand::BRACE,
		HeroCommand::PROTECT, HeroCommand::FLANK, HeroCommand::VANGUARD})
		expectReason(retired, {}, Reason::UNAVAILABLE);
	const auto heroID = battle()->getSide(BattleSide::ATTACKER).heroID;
	battle()->getSide(BattleSide::ATTACKER).heroID = ObjectInstanceID::NONE;
	expectReason(HeroCommand::FEINT, {first->unitId()}, Reason::UNAVAILABLE);
	battle()->getSide(BattleSide::ATTACKER).heroID = heroID;
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	expectReason(HeroCommand::FEINT, {first->unitId()}, Reason::UNAVAILABLE);
}

TEST_F(HeroOrderTargetRejectionTest, UnsupportedRulesCannotOfferAnOrderReasonOfNone)
{
	useCommands = false;
	prepareTargets();
	expectReason(HeroCommand::FEINT, {first->unitId()}, Reason::UNAVAILABLE);
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::UNAVAILABLE);
}

TEST_F(HeroOrderTargetRejectionTest, FocusFireDistinguishesLivingUnavailableFromDeadTargets)
{
	prepareTargets();
	addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(120), 10);
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::NONE);
	// A living stack without a battlefield hex is unavailable for targeting.
	const auto position = enemy->getPosition();
	enemy->setPosition(BattleHex::INVALID);
	ASSERT_TRUE(enemy->alive());
	ASSERT_FALSE(enemy->isValidTarget());
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::TARGET_UNAVAILABLE);
	EXPECT_FALSE(battle()->battleCanConfirmHeroCommand(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, enemy->unitId()));
	enemy->setPosition(position);

	const Bonus stopped(BonusDuration::ONE_BATTLE,
		BonusType::INVINCIBLE, BonusSource::OTHER, 1, BonusSourceID());
	enemy->addNewBonus(std::make_shared<Bonus>(stopped));
	ASSERT_TRUE(enemy->isValidTarget());
	ASSERT_TRUE(enemy->isInvincible());
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::INVULNERABLE);
	EXPECT_FALSE(battle()->battleCanConfirmHeroCommand(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, enemy->unitId()));
	// Remove the invincibility fixture through the
	// normal effect-removal packet before constructing the separate dead target.
	SetStackEffect unstopped;
	unstopped.battleID = BattleID(0);
	unstopped.toRemove.emplace_back(enemy->unitId(), std::vector<Bonus>{stopped});
	gameHandler->sendAndApply(unstopped);
	ASSERT_TRUE(enemy->isValidTarget());
	ASSERT_FALSE(enemy->isInvincible());
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::NONE);
	auto dead = enemy->acquireState();
	int64_t damage = dead->getAvailableHealth();
	dead->damage(damage);
	ASSERT_FALSE(dead->alive());
	BattleUnitsChanged killed;
	killed.battleID = BattleID(0);
	killed.changedStacks.emplace_back(enemy->unitId(), UnitChanges::EOperation::UPDATE);
	killed.changedStacks.back().data = dead->save();
	killed.changedStacks.back().healthDelta = -damage;
	gameHandler->sendAndApply(killed);
	ASSERT_FALSE(enemy->alive());
	expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::NOT_LIVING);
}

TEST_F(HeroOrderTargetRejectionTest, RegisteredRejectionTextsMatchStatusBarKeys)
{
	startGame();
	const std::pair<const char *, const char *> texts[] = {
		{"unavailable", "This Command is no longer available."},
		{"targetCount", "Select the required number of stacks."},
		{"noStack", "Select a stack."},
		{"notLiving", "Select a living stack."},
		{"targetUnavailable", "This stack cannot currently be targeted."},
		{"friendlyRequired", "Select a stack you control."},
		{"enemyRequired", "Select an enemy stack."},
		{"ordinaryRequired", "Select an ordinary creature stack."},
		{"invulnerable", "This target is invulnerable."},
		{"noFocusRecipient", "No eligible friendly stack can attack this target."},
		{"activationUnspent", "This stack has not spent its activation."},
		{"noRecipient", "No eligible friendly stack can receive this Command."},
		{"generic", "This stack is not a legal target."}
	};
	for(const auto & [suffix, expected] : texts)
	{
		const std::string key = std::string("new-horizons.combat.orders.targetRejection.") + suffix;
		const auto translated = LIBRARY->generaltexth->translate(key);
		EXPECT_NE(translated, key);
		EXPECT_EQ(translated, expected) << key;
	}
}

TEST_F(HeroOrderTargetRejectionTest, RepeatedQueriesDoNotChangeUnitsAllowancesManaRngOrPackets)
{
	prepareTargets();
	const auto allowances = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	const auto firstBefore = first->acquireState()->save();
	const auto secondBefore = second->acquireState()->save();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto rng = randomState();
	const auto actions = server.startedActions.size();
	const auto orders = server.orderStateUpdates.size();
	for(int i = 0; i < 5; ++i)
	{
		expectReason(HeroCommand::STAND_READY, {first->unitId()}, Reason::NONE);
		expectReason(HeroCommand::SECOND_WIND, {second->unitId()}, Reason::ACTIVATION_UNSPENT);
		expectReason(HeroCommand::FOCUS_FIRE, {enemy->unitId()}, Reason::NONE);
	}
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowances);
	EXPECT_EQ(first->acquireState()->save(), firstBefore);
	EXPECT_EQ(second->acquireState()->save(), secondBefore);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(randomState(), rng);
	EXPECT_EQ(server.startedActions.size(), actions);
	EXPECT_EQ(server.orderStateUpdates.size(), orders);
}
