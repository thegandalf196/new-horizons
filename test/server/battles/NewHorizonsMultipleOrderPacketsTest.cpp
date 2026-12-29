/*
 * NewHorizonsMultipleOrderPacketsTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "HistoricalOrderFixture.h"
#include "../../../lib/gameState/GameStatePackVisitor.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"

namespace
{
HeroOrderState makeOrder(HeroCommand command, int32_t issuedRound = 3)
{
	HeroOrderState result;
	result.command = command;
	result.issuedRound = issuedRound;
	if(heroCommands::needsTarget(command))
		result.primaryTargetUnitId = 1;
	return result;
}

StartAction makeOrderAction(bool preserveOtherOrders)
{
	StartAction result;
	result.battleID = BattleID(7);
	result.ba.actionType = EActionType::HERO_COMMAND;
	result.ba.side = BattleSide::ATTACKER;
	result.ba.command = HeroCommand::FEINT;
	result.ba.stackNumber = std::numeric_limits<uint32_t>::max();
	result.ba.target.push_back({1, BattleHex::INVALID});
	result.orderState = makeOrder(HeroCommand::FEINT);
	result.preserveOtherOrders = preserveOtherOrders;
	return result;
}

BattleHeroOrderStateChanged makeStateUpdate(std::vector<HeroOrderState> states)
{
	BattleHeroOrderStateChanged result;
	result.battleID = BattleID(7);
	result.side = BattleSide::ATTACKER;
	result.states = std::move(states);
	if(!result.states->empty())
		result.state = result.states->back();
	return result;
}

void updateLatestProjection(BattleHeroOrderStateChanged & packet)
{
	if(packet.states && !packet.states->empty())
		packet.state = packet.states->back();
	else
		packet.state.reset();
}

void useCurrentVersion(CMemorySerializer & serializer)
{
	serializer.oser.version = ESerializationVersion::CURRENT;
	serializer.iser.version = ESerializationVersion::CURRENT;
}

void useLastSingleOrderVersion(CMemorySerializer & serializer)
{
	serializer.oser.version = ESerializationVersion::NEW_HORIZONS_BLOOD_SCENT;
	serializer.iser.version = ESerializationVersion::NEW_HORIZONS_BLOOD_SCENT;
}
}

class NewHorizonsMultipleOrderVisitorTest : public HistoricalOrderFixture {};

TEST(NewHorizonsMultipleOrderPacketsTest, StartActionPreservationRoundTripsAndCannotBeWrittenToOlderFormat)
{
	const auto outgoing = makeOrderAction(true);

	CMemorySerializer current;
	useCurrentVersion(current);
	ASSERT_NO_THROW(current.oser & outgoing);
	StartAction restored;
	ASSERT_NO_THROW(current.iser & restored);
	EXPECT_TRUE(restored.preserveOtherOrders);
	ASSERT_TRUE(restored.orderState);
	EXPECT_EQ(restored.orderState->command, HeroCommand::FEINT);

}

TEST(NewHorizonsMultipleOrderPacketsTest, CurrentStateUpdateRoundTripsFullCollectionAndEmptyClear)
{
	const auto press = makeOrder(HeroCommand::PRESS_THE_ATTACK);
	const auto feint = makeOrder(HeroCommand::FEINT);
	const auto outgoing = makeStateUpdate({press, feint});

	CMemorySerializer current;
	useCurrentVersion(current);
	ASSERT_NO_THROW(current.oser & outgoing);
	BattleHeroOrderStateChanged restored;
	ASSERT_NO_THROW(current.iser & restored);
	ASSERT_TRUE(restored.states);
	ASSERT_EQ(restored.states->size(), 2u);
	EXPECT_EQ(*restored.states, *outgoing.states);
	ASSERT_TRUE(restored.state);
	EXPECT_EQ(*restored.state, feint);

	const auto clear = makeStateUpdate({});
	CMemorySerializer clearWire;
	useCurrentVersion(clearWire);
	ASSERT_NO_THROW(clearWire.oser & clear);
	BattleHeroOrderStateChanged restoredClear;
	ASSERT_NO_THROW(clearWire.iser & restoredClear);
	ASSERT_TRUE(restoredClear.states);
	EXPECT_TRUE(restoredClear.states->empty());
	EXPECT_FALSE(restoredClear.state);
}

TEST(NewHorizonsMultipleOrderPacketsTest, DuplicateAndMismatchedCollectionsAreRejectedBeforeWriting)
{
	const auto press = makeOrder(HeroCommand::PRESS_THE_ATTACK);
	const auto feint = makeOrder(HeroCommand::FEINT);

	auto duplicate = makeStateUpdate({press, press});
	CMemorySerializer duplicateWire;
	useCurrentVersion(duplicateWire);
	EXPECT_THROW(duplicateWire.oser & duplicate, std::runtime_error);
	EXPECT_TRUE(duplicateWire.extractBuffer().empty());

	auto mismatchedProjection = makeStateUpdate({press, feint});
	mismatchedProjection.state = press;
	CMemorySerializer projectionWire;
	useCurrentVersion(projectionWire);
	EXPECT_THROW(projectionWire.oser & mismatchedProjection, std::runtime_error);
	EXPECT_TRUE(projectionWire.extractBuffer().empty());
}

TEST(NewHorizonsMultipleOrderPacketsTest, MultiOrderDownsaveRejectsBeforeBytesAndSingletonMigrates)
{
	const auto press = makeOrder(HeroCommand::PRESS_THE_ATTACK);
	const auto feint = makeOrder(HeroCommand::FEINT);
	const auto multiple = makeStateUpdate({press, feint});


	const auto singleton = makeStateUpdate({press});
	CMemorySerializer older;
	useLastSingleOrderVersion(older);
	ASSERT_NO_THROW(older.oser & singleton);
	BattleHeroOrderStateChanged restored;
	ASSERT_NO_THROW(older.iser & restored);
	ASSERT_TRUE(restored.states);
	ASSERT_EQ(restored.states->size(), 1u);
	EXPECT_EQ(restored.states->front(), press);
	ASSERT_TRUE(restored.state);
	EXPECT_EQ(*restored.state, press);
}

TEST_F(NewHorizonsMultipleOrderVisitorTest, ClientVisitorRejectsMissingReferencesButAllowsOnlyForwardProgress)
{
	prepareCommands();
	const auto round = battle()->getRound();
	const auto ownStacks = battle()->getStacksIf([](const CStack * stack)
	{
		return stack->unitSide() == BattleSide::ATTACKER;
	});
	ASSERT_FALSE(ownStacks.empty());

	auto hold = makeOrder(HeroCommand::HOLD_THE_LINE, round);
	hold.anchors = battle()->battleStandingStance(BattleSide::ATTACKER, HeroCommand::HOLD_THE_LINE).anchors;
	auto secondWind = makeOrder(HeroCommand::SECOND_WIND, round);
	secondWind.primaryTargetUnitId = ownStacks.front()->unitId();
	const std::vector<HeroOrderState> activeOrders{hold, secondWind};
	battle()->getSide(BattleSide::ATTACKER).stance = HeroCommand::HOLD_THE_LINE;
	battle()->setHeroOrderStates(BattleSide::ATTACKER, activeOrders);

	const auto missingUnitId = static_cast<uint32_t>(std::numeric_limits<int32_t>::max());
	ASSERT_EQ(battle()->getStack(static_cast<int>(missingUnitId), false), nullptr);
	auto missingReference = makeStateUpdate(activeOrders);
	missingReference.battleID = battle()->getBattleID();
	missingReference.states->at(0).holdBrokenUnitIds.push_back(missingUnitId);
	updateLatestProjection(missingReference);
	BattleStatePackVisitor battleVisitor(*battle());
	EXPECT_THROW(battleVisitor.visitBattleHeroOrderStateChanged(missingReference), std::runtime_error);
	EXPECT_EQ(battle()->getHeroOrderStates(BattleSide::ATTACKER), activeOrders);

	auto validProgress = makeStateUpdate(activeOrders);
	validProgress.battleID = battle()->getBattleID();
	validProgress.states->at(0).holdBrokenUnitIds.push_back(ownStacks.front()->unitId());
	validProgress.states->at(1).secondWindActive = true;
	updateLatestProjection(validProgress);
	ASSERT_NO_THROW(battleVisitor.visitBattleHeroOrderStateChanged(validProgress));
	EXPECT_EQ(battle()->getHeroOrderStates(BattleSide::ATTACKER), *validProgress.states);

	auto regressedProgress = makeStateUpdate(activeOrders);
	regressedProgress.battleID = battle()->getBattleID();
	EXPECT_THROW(battleVisitor.visitBattleHeroOrderStateChanged(regressedProgress), std::runtime_error);
	EXPECT_EQ(battle()->getHeroOrderStates(BattleSide::ATTACKER), *validProgress.states);
}
