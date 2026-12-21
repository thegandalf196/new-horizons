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
/// Vanguard can still be running from an earlier round when that happens.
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
		// Formation rating 300 gives Vanguard its maximum of three rounds.
		for(auto * hero : {attackerSideHero, defenderSideHero})
			for(const auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE})
				hero->setPrimarySkill(skill, 300, ChangeValueMode::ABSOLUTE);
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

	void issueAs(BattleSide side, HeroCommand command)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = (side == BattleSide::ATTACKER ? attackerStack : defenderStack)->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(side),
			BattleAction::makeHeroCommand(side, command)));
	}

	/// Issues Vanguard and ends the round, so that it is running from an earlier round.
	void carryVanguardIntoNextRound(BattleSide side)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		ASSERT_NO_FATAL_FAILURE(issueAs(side, HeroCommand::VANGUARD));
		const auto vanguard = battle()->getHeroOrderState(side, HeroCommand::VANGUARD);
		ASSERT_TRUE(vanguard && vanguard->revision);
		ASSERT_EQ(vanguard->revision->expiresAfterRound, vanguard->issuedRound + 2);
		ASSERT_NO_FATAL_FAILURE(endRound());
		ASSERT_LT(vanguard->issuedRound, battle()->getRound());
		ASSERT_EQ(battle()->getHeroOrderStates(side).size(), 1u);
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

class HeroOrderLifetimeActionTest : public HeroOrderLifetimeUpdateTest,
	public ::testing::WithParamInterface<std::tuple<BattleSide, HeroCommand>>
{
};

TEST_P(HeroOrderLifetimeActionTest, LaterOrderCanMakeProgressWhileVanguardStillRuns)
{
	const auto [side, laterOrder] = GetParam();
	ASSERT_NO_FATAL_FAILURE(carryVanguardIntoNextRound(side));
	ASSERT_NO_FATAL_FAILURE(issueAs(side, laterOrder));

	auto * actor = side == BattleSide::ATTACKER ? attackerStack : defenderStack;
	auto * target = side == BattleSide::ATTACKER ? defenderStack : attackerStack;
	const BattleHex attackFrom(side == BattleSide::ATTACKER ? DEFENDER_HEX - 1 : ATTACKER_HEX + 1);
	const auto updatesBefore = server.orderStateUpdates.size();
	bool accepted = false;
	ASSERT_NO_THROW(accepted = gameHandler->battles->makePlayerBattleAction(BattleID(0),
		battle()->sideToPlayer(side), BattleAction::makeMeleeAttack(actor, target->getPosition(), attackFrom)));
	ASSERT_TRUE(accepted);

	EXPECT_GT(server.orderStateUpdates.size(), updatesBefore) << "The attack must re-send the Orders";
	const auto orders = battle()->getHeroOrderStates(side);
	ASSERT_EQ(orders.size(), 2u);
	EXPECT_EQ(orders[0].command, HeroCommand::VANGUARD);
	EXPECT_EQ(orders[1].command, laterOrder);
	EXPECT_TRUE(orders[1].containsConsumed(actor->unitId()) || orders[1].containsHoldBroken(actor->unitId()));
}

INSTANTIATE_TEST_SUITE_P(BothSides, HeroOrderLifetimeActionTest, ::testing::Combine(
	::testing::Values(BattleSide::ATTACKER, BattleSide::DEFENDER),
	::testing::Values(HeroCommand::CHARGE, HeroCommand::HOLD_THE_LINE)));

class HeroOrderLifetimeRoundTest : public HeroOrderLifetimeUpdateTest,
	public ::testing::WithParamInterface<BattleSide>
{
};

TEST_P(HeroOrderLifetimeRoundTest, VanguardIsAcceptedInEveryRoundItLastsByTheServerTheClientAndASave)
{
	const auto side = GetParam();
	ASSERT_NO_FATAL_FAILURE(carryVanguardIntoNextRound(side));
	for(int elapsed = 1; elapsed < 3; ++elapsed)
	{
		auto update = resend(side);
		ASSERT_EQ(update.states->size(), 1u);
		EXPECT_NO_THROW(gameHandler->sendAndApply(update));

		const auto restored = CMemorySerializer::deepCopy(*battle(), gameState().get());
		ASSERT_NE(restored, nullptr);
		EXPECT_EQ(restored->getHeroOrderStates(side), *update.states);
		BattleStatePackVisitor detached(*restored);
		EXPECT_NO_THROW(detached.visitBattleHeroOrderStateChanged(update));
		ASSERT_NO_FATAL_FAILURE(endRound());
	}
	EXPECT_TRUE(battle()->getHeroOrderStates(side).empty()) << "Vanguard ends after its third round";
}

INSTANTIATE_TEST_SUITE_P(BothSides, HeroOrderLifetimeRoundTest,
	::testing::Values(BattleSide::ATTACKER, BattleSide::DEFENDER));

TEST_F(HeroOrderLifetimeUpdateTest, VanguardStandsBesideACarriedOrderButAnExpiredOrderIsStillRejected)
{
	ASSERT_NO_FATAL_FAILURE(carryVanguardIntoNextRound(BattleSide::ATTACKER));
	HeroOrderState earlier;
	earlier.command = HeroCommand::RIPOSTE;
	earlier.issuedRound = battle()->getRound() - 1;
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
TEST(HeroOrderLifetimeRule, VanguardStandsUntilItsExpiryAndOtherOrdersOnlyWithCarryRecipients)
{
	HeroOrderState vanguard;
	vanguard.command = HeroCommand::VANGUARD;
	vanguard.issuedRound = 2;
	vanguard.revision.emplace();
	vanguard.revision->expiresAfterRound = 4;
	EXPECT_FALSE(vanguard.standsInRound(1));
	for(const int round : {2, 3, 4})
		EXPECT_TRUE(vanguard.standsInRound(round)) << round;
	EXPECT_FALSE(vanguard.standsInRound(5));

	for(const auto command : heroCommands::CANONICAL_COMMANDS)
	{
		if(command == HeroCommand::VANGUARD)
			continue;
		HeroOrderState order;
		order.command = command;
		order.issuedRound = 2;
		EXPECT_FALSE(order.standsInRound(1));
		EXPECT_TRUE(order.standsInRound(2));
		EXPECT_FALSE(order.standsInRound(3));
		order.divineDisciplineRecipientUnitIds = {7};
		EXPECT_FALSE(order.standsInRound(1));
		EXPECT_TRUE(order.standsInRound(3));
	}
}
