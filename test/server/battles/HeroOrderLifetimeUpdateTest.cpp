/*
 * HeroOrderLifetimeUpdateTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/gameState/GameStatePackVisitor.h"
#include "../../../lib/serializer/CMemorySerializer.h"

/// The server re-sends a side's whole Order collection whenever one of its Orders makes progress.
/// The stance chosen in an earlier round is in that collection, renewed for the round.
class HeroOrderLifetimeUpdateTest : public HeroCommandFixture
{
protected:
	CStack * attackerStack = nullptr;
	CStack * defenderStack = nullptr;

	static constexpr int ATTACKER_HEX = 70;
	static constexpr int DEFENDER_HEX = 77;

	CStack * pikemen(BattleSide side, int hex)
	{
		auto * unit = addStack(side, creatureByName("core:pikeman"), BattleHex(hex), 1000);
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::NO_MORALE, BonusSource::OTHER, 1, BonusSourceID()));
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::STACKS_SPEED, BonusSource::OTHER, 10, BonusSourceID()));
		return unit;
	}

	void prepare()
	{
		startGame();
		startBattle();
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		attackerStack = pikemen(BattleSide::ATTACKER, ATTACKER_HEX);
		defenderStack = pikemen(BattleSide::DEFENDER, DEFENDER_HEX);
		beginCombat();
	}

	void issueAs(BattleSide side, HeroCommand command, const CStack * target = nullptr)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = (side == BattleSide::ATTACKER ? attackerStack : defenderStack)->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(side),
			target ? BattleAction::makeTargetedHeroCommand(side, command, target->unitId())
				: BattleAction::makeHeroCommand(side, command)));
	}

	/// Chooses Hold the Line and ends the round, so that the stance stands from an earlier choice.
	void carryStanceIntoNextRound(BattleSide side)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		ASSERT_NO_FATAL_FAILURE(issueAs(side, HeroCommand::HOLD_THE_LINE));
		const auto chosenIn = battle()->getRound();
		ASSERT_NO_FATAL_FAILURE(endRound());
		ASSERT_LT(chosenIn, battle()->getRound());
		ASSERT_EQ(battle()->getHeroOrderStates(side).size(), 1u);
		ASSERT_EQ(battle()->getHeroOrderStates(side).front().issuedRound, battle()->getRound());
	}

	BattleHeroOrderStateChanged resend(BattleSide side) const
	{
		BattleHeroOrderStateChanged update;
		update.battleID = BattleID(0);
		update.side = side;
		update.states = battle()->getHeroOrderStates(side);
		if(!update.states->empty())
			update.state = update.states->back();
		return update;
	}
};

class HeroOrderLifetimeSideTest : public HeroOrderLifetimeUpdateTest,
	public ::testing::WithParamInterface<BattleSide>
{
};

TEST_P(HeroOrderLifetimeSideTest, TheStanceMakesProgressBesideALaterOrder)
{
	const auto side = GetParam();
	ASSERT_NO_FATAL_FAILURE(carryStanceIntoNextRound(side));
	auto * actor = side == BattleSide::ATTACKER ? attackerStack : defenderStack;
	auto * target = side == BattleSide::ATTACKER ? defenderStack : attackerStack;
	ASSERT_NO_FATAL_FAILURE(issueAs(side, HeroCommand::FOCUS_FIRE, target));

	const BattleHex attackFrom(side == BattleSide::ATTACKER ? DEFENDER_HEX - 1 : ATTACKER_HEX + 1);
	const auto updatesBefore = server.orderStateUpdates.size();
	bool accepted = false;
	ASSERT_NO_THROW(accepted = gameHandler->battles->makePlayerBattleAction(BattleID(0),
		battle()->sideToPlayer(side), BattleAction::makeMeleeAttack(actor, target->getPosition(), attackFrom)));
	ASSERT_TRUE(accepted);

	EXPECT_GT(server.orderStateUpdates.size(), updatesBefore) << "The attack must re-send the Orders";
	const auto orders = battle()->getHeroOrderStates(side);
	ASSERT_EQ(orders.size(), 2u);
	const auto stance = battle()->getHeroOrderState(side, HeroCommand::HOLD_THE_LINE);
	ASSERT_TRUE(stance);
	EXPECT_TRUE(stance->containsHoldBroken(actor->unitId()));
	EXPECT_TRUE(battle()->getHeroOrderState(side, HeroCommand::FOCUS_FIRE));
}

TEST_P(HeroOrderLifetimeSideTest, TheStanceIsAcceptedInEveryRoundByTheServerTheClientAndASave)
{
	const auto side = GetParam();
	ASSERT_NO_FATAL_FAILURE(carryStanceIntoNextRound(side));
	for(int elapsed = 0; elapsed < 3; ++elapsed)
	{
		SCOPED_TRACE(elapsed);
		auto update = resend(side);
		ASSERT_EQ(update.states->size(), 1u);
		EXPECT_EQ(update.states->front().command, HeroCommand::HOLD_THE_LINE);
		EXPECT_NO_THROW(gameHandler->sendAndApply(update));

		const auto restored = CMemorySerializer::deepCopy(*battle(), gameState().get());
		ASSERT_NE(restored, nullptr);
		EXPECT_EQ(restored->getHeroOrderStates(side), *update.states);
		BattleStatePackVisitor detached(*restored);
		EXPECT_NO_THROW(detached.visitBattleHeroOrderStateChanged(update));
		ASSERT_NO_FATAL_FAILURE(endRound());
	}
	EXPECT_EQ(battle()->battleGetStance(side), HeroCommand::HOLD_THE_LINE);
}

INSTANTIATE_TEST_SUITE_P(BothSides, HeroOrderLifetimeSideTest,
	::testing::Values(BattleSide::ATTACKER, BattleSide::DEFENDER));

TEST_F(HeroOrderLifetimeUpdateTest, ACarriedOrderStandsBesideTheStanceButAnExpiredOneIsRejected)
{
	ASSERT_NO_FATAL_FAILURE(carryStanceIntoNextRound(BattleSide::ATTACKER));
	HeroOrderState earlier;
	earlier.command = HeroCommand::FEINT;
	earlier.issuedRound = battle()->getRound() - 1;
	earlier.primaryTargetUnitId = attackerStack->unitId();
	auto orders = battle()->getHeroOrderStates(BattleSide::ATTACKER);
	orders.push_back(earlier);

	battle()->setHeroOrderStates(BattleSide::ATTACKER, orders);
	auto expired = resend(BattleSide::ATTACKER);
	EXPECT_THROW(gameHandler->sendAndApply(expired), std::runtime_error);
	BattleStatePackVisitor detached(*battle());
	EXPECT_THROW(detached.visitBattleHeroOrderStateChanged(expired), std::runtime_error);

	orders.back().divineDisciplineRecipientUnitIds = {attackerStack->unitId()};
	battle()->setHeroOrderStates(BattleSide::ATTACKER, orders);
	auto carried = resend(BattleSide::ATTACKER);
	EXPECT_NO_THROW(gameHandler->sendAndApply(carried));
	EXPECT_NO_THROW(detached.visitBattleHeroOrderStateChanged(carried));
}

/// Needs no game data, so it also runs where the battle tests above are skipped.
TEST(HeroOrderLifetimeRule, ARecordStandsForItsRoundAndLongerOnlyWithCarryRecipients)
{
	for(const auto command : heroCommands::CANONICAL_COMMANDS)
	{
		HeroOrderState order;
		order.command = command;
		order.issuedRound = 2;
		EXPECT_FALSE(order.standsInRound(1));
		EXPECT_TRUE(order.standsInRound(2));
		EXPECT_FALSE(order.standsInRound(3));
		order.divineDisciplineRecipientUnitIds = {7};
		EXPECT_FALSE(order.standsInRound(1));
		EXPECT_TRUE(order.standsInRound(3));
		EXPECT_EQ(order.standsInRound(4), command != HeroCommand::FEINT && command != HeroCommand::STAND_READY);
	}
}
