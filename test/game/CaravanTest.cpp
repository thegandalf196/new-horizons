/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "CaravanTestFixture.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/callback/CCallback.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace caravanTest
{
TEST_F(CaravanTest, DwellingBatchIsAtomicAndCannotBePurchasedTwice)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CaravanCommand order;
	order.action = caravans::Action::Recruit;
	order.player = owner;
	order.destination = target->id;
	order.expectedNextId = gameState()->nextCaravanId;
	order.purchases = {{firstDwelling->id, 0, archer, 2}, {secondDwelling->id, 0, archer, 3},
		{secondDwelling->id, 0, pikeman, 2}};
	const auto cost = firstDwelling->getTotalRecruitmentCost(archer, 2)
		+ secondDwelling->getTotalRecruitmentCost(archer, 3) + secondDwelling->getTotalRecruitmentCost(pikeman, 2);
	const GameResID gold(EGameResID::GOLD);
	ASSERT_GT(cost[gold], 0);
	SetResources treasury;
	treasury.mode = ChangeValueMode::ABSOLUTE;
	treasury.player = owner;
	treasury.res = cost;
	--treasury.res[gold];
	gameState()->apply(treasury);
	const auto funds = [this]() { return gameState()->getPlayerState(owner)->resources; };
	const auto insufficient = funds();
	EXPECT_FALSE(handler->handleCaravanCommand(order));
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_EQ(funds(), insufficient);
	EXPECT_EQ(firstDwelling->creatures.front().first, 8U);
	EXPECT_EQ(secondDwelling->creatures.front().first, 9U);

	treasury.res = cost * 3;
	gameState()->apply(treasury);
	const auto before = funds();
	ASSERT_TRUE(handler->handleCaravanCommand(order));
	ASSERT_EQ(gameState()->caravans.size(), 2U);
	EXPECT_EQ(funds(), before - cost);
	EXPECT_EQ(firstDwelling->creatures.front().first, 6U);
	EXPECT_EQ(secondDwelling->creatures.front().first, 4U);
	EXPECT_EQ(troopCount(*target, archer), 0);
	EXPECT_FALSE(handler->handleCaravanCommand(order));
	EXPECT_EQ(funds(), before - cost);
	EXPECT_EQ(gameState()->caravans.size(), 2U);

	changeOwner(*firstDwelling, enemy);
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*target, archer), 5);
	EXPECT_EQ(troopCount(*target, pikeman), 2);
}

TEST_F(CaravanTest, TransferBlocksThenResumesAfterEnemyLeavesPassage)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	narrowPassage(false);
	moveEnemy(passage);
	const auto order = transfer();
	const auto funds = gameState()->getPlayerState(owner)->resources;
	EXPECT_FALSE(handler->handleCaravanCommand(order));
	EXPECT_EQ(troopCount(*origin, archer), 11);
	moveEnemy({27, 25, 0});
	ASSERT_TRUE(handler->handleCaravanCommand(order));
	EXPECT_EQ(troopCount(*origin, archer), 7);
	EXPECT_EQ(gameState()->getPlayerState(owner)->resources, funds);
	ASSERT_EQ(gameState()->caravans.size(), 1U);
	const auto start = pending().position;
	moveEnemy(passage);
	handler->advanceCaravans(owner);
	ASSERT_EQ(gameState()->caravans.size(), 1U);
	EXPECT_EQ(pending().position, start);
	EXPECT_EQ(pending().status, caravans::Status::Blocked);
	EXPECT_EQ(pending().cargo.front()->getCount(), 4);
	moveEnemy({27, 25, 0});
	handler->advanceCaravans(enemy);
	EXPECT_EQ(pending().position, start);

	changeOwner(*origin, enemy);
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*origin, archer), 7);
	EXPECT_EQ(troopCount(*target, archer), 4);
	handler->advanceCaravans(owner);
	EXPECT_EQ(troopCount(*target, archer), 4);
}

TEST_F(CaravanTest, ReroutesAutomaticallyWhenAnAlternatePassageRemainsOpen)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	narrowPassage(true);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	const auto start = pending().position;
	moveEnemy(passage);
	handler->advanceCaravans(owner);
	ASSERT_EQ(gameState()->caravans.size(), 1U);
	EXPECT_EQ(pending().status, caravans::Status::Travelling);
	EXPECT_NE(pending().position, start);
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*target, archer), 4);
}

TEST_F(CaravanTest, DestinationCaptureRequiresExplicitRedirectionAndRecallKeepsPosition)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	handler->advanceCaravans(owner);
	ASSERT_EQ(gameState()->caravans.size(), 1U);
	const auto position = pending().position;
	ASSERT_NE(position, origin->visitablePos());
	changeOwner(*target, enemy);
	EXPECT_EQ(pending().status, caravans::Status::AwaitingRedirection);
	changeOwner(*target, owner);
	handler->advanceCaravans(owner);
	EXPECT_EQ(pending().status, caravans::Status::AwaitingRedirection);
	EXPECT_EQ(pending().position, position);

	CaravanCommand redirect;
	redirect.action = caravans::Action::Redirect;
	redirect.player = owner;
	redirect.id = pending().id;
	redirect.destination = thirdTown->id;
	redirect.expectedJourney = pending();
	ASSERT_TRUE(handler->handleCaravanCommand(redirect));
	EXPECT_EQ(pending().destination, thirdTown->id);
	EXPECT_EQ(pending().position, position);
	handler->advanceCaravans(owner);
	ASSERT_EQ(gameState()->caravans.size(), 1u);
	const auto redirectedPosition = pending().position;
	EXPECT_NE(redirectedPosition, position);
	redirect.destination = origin->id;
	EXPECT_FALSE(handler->handleCaravanCommand(redirect));
	EXPECT_EQ(pending().destination, thirdTown->id);
	redirect.expectedJourney = pending();
	ASSERT_TRUE(handler->handleCaravanCommand(redirect));
	EXPECT_EQ(pending().destination, origin->id);
	EXPECT_EQ(pending().position, redirectedPosition);
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*origin, archer), 11);
	EXPECT_EQ(troopCount(*target, archer), 0);
	EXPECT_EQ(troopCount(*thirdTown, archer), 0);
}

TEST_F(CaravanTest, ArrivalWaitsForGarrisonSpaceAndResumingAnActingTurnDoesNotAdvanceAgain)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
		target->addToSlot(SlotID(slot), CreatureID(14 + slot), 1);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	handler->turnOrder->addPlayer(owner);
	handler->turnOrder->onGameStarted();
	ASSERT_EQ(gameState()->caravans.size(), 1U);
	const auto firstTurn = pending().position;
	EXPECT_NE(firstTurn, origin->visitablePos());
	handler->turnOrder->onGameStarted();
	EXPECT_EQ(pending().position, firstTurn);
	for(int i = 0; i < 20 && pending().status == caravans::Status::Travelling; ++i)
	{
		handler->advanceCaravans(owner);
		ASSERT_EQ(gameState()->caravans.size(), 1U);
	}
	EXPECT_EQ(pending().position, target->visitablePos());
	EXPECT_EQ(pending().status, caravans::Status::AwaitingGarrisonSpace);
	EXPECT_EQ(pending().cargo.front()->getCount(), 4);
	target->eraseStack(SlotID(6));
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*target, archer), 4);
}

TEST_F(CaravanTest, EqualDistanceRedirectionRejectsThePreviousCommandSnapshot)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	CaravanCommand redirect;
	redirect.action = caravans::Action::Redirect;
	redirect.player = owner;
	redirect.id = pending().id;
	redirect.destination = thirdTown->id;
	redirect.expectedJourney = pending();
	const auto before = *redirect.expectedJourney;
	ASSERT_TRUE(handler->handleCaravanCommand(redirect));
	EXPECT_EQ(pending().travelled, before.travelled);
	EXPECT_FALSE(handler->handleCaravanCommand(redirect));
	EXPECT_EQ(pending().destination, thirdTown->id);
}

TEST_F(CaravanTest, ReturningToOriginalDestinationStillRejectsOldRedirectRevision)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	CaravanCommand old;
	old.action = caravans::Action::Redirect;
	old.player = owner;
	old.id = pending().id;
	old.destination = thirdTown->id;
	old.expectedJourney = pending();
	ASSERT_TRUE(handler->handleCaravanCommand(old));
	CaravanCommand back = old;
	back.destination = target->id;
	back.expectedJourney = pending();
	ASSERT_TRUE(handler->handleCaravanCommand(back));
	EXPECT_EQ(pending().position, old.expectedJourney->position);
	EXPECT_EQ(pending().destination, old.expectedJourney->destination);
	EXPECT_EQ(pending().travelled, old.expectedJourney->travelled);
	EXPECT_GT(pending().revision, old.expectedJourney->revision);
	EXPECT_FALSE(handler->handleCaravanCommand(old));
	EXPECT_EQ(pending().destination, target->id);
}

TEST_F(CaravanTest, ExhaustedRevisionRejectsRedirectWithoutMutation)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	gameState()->caravans.begin()->second.revision = std::numeric_limits<uint64_t>::max() - 1;
	CaravanCommand order;
	order.action = caravans::Action::Redirect;
	order.player = owner;
	order.id = pending().id;
	order.destination = thirdTown->id;
	order.expectedJourney = pending();
	EXPECT_FALSE(handler->handleCaravanCommand(order));
	EXPECT_EQ(pending(), *order.expectedJourney);
}

TEST_F(CaravanTest, DispatchIsDecidedByTheRouteTheSenderKnows)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	narrowPassage(false);
	startFogOfWar();
	moveEnemy(passage);
	ASSERT_FALSE(gameState()->sightWatch.isSeenNow(*gameState(), gameState()->getPlayerTeam(owner)->id, passage));
	const auto sender = makeCallback(owner);

	for(const bool human : {true, false})
	{
		SCOPED_TRACE(human ? "human sender" : "computer sender");
		gameState()->players.at(owner).human = human;
		const auto id = gameState()->nextCaravanId;
		const auto estimate = sender->estimateCaravanTravel(origin->visitablePos(), target);
		ASSERT_TRUE(estimate);
		ASSERT_TRUE(handler->handleCaravanCommand(transfer(2))) << "a refusal would tell of the hero out of sight";
		const auto & sent = gameState()->caravans.at(id);
		EXPECT_EQ(sent.status, caravans::Status::Travelling);
		EXPECT_EQ(sent.remainingDays, estimate->days);
	}

	CaravanCommand recruit;
	recruit.action = caravans::Action::Recruit;
	recruit.player = owner;
	recruit.destination = target->id;
	recruit.expectedNextId = gameState()->nextCaravanId;
	recruit.purchases = {{firstDwelling->id, 0, archer, 1}};
	SetResources treasury;
	treasury.mode = ChangeValueMode::ABSOLUTE;
	treasury.player = owner;
	treasury.res = firstDwelling->getTotalRecruitmentCost(archer, 1);
	gameState()->apply(treasury);
	EXPECT_TRUE(handler->handleCaravanCommand(recruit));
	EXPECT_EQ(gameState()->caravans.size(), 3U);
}

TEST_F(CaravanTest, AnUnseenBlockStopsTheCaravanOnItsWay)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	narrowPassage(false);
	startFogOfWar();
	moveEnemy(passage);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	const auto start = pending().position;
	handler->advanceCaravans(owner);
	EXPECT_EQ(pending().status, caravans::Status::Blocked);
	EXPECT_EQ(pending().position, start);
	EXPECT_EQ(pending().cargo.front()->getCount(), 4);

	CaravanCommand again;
	again.action = caravans::Action::Redirect;
	again.player = owner;
	again.id = pending().id;
	again.destination = target->id;
	again.expectedJourney = pending();
	ASSERT_TRUE(handler->handleCaravanCommand(again));
	EXPECT_EQ(pending().status, caravans::Status::Travelling) << "the answer to an order tells only what the owner knows";
	handler->advanceCaravans(owner);
	EXPECT_EQ(pending().status, caravans::Status::Blocked);

	moveEnemy({27, 25, 0});
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*target, archer), 4);
}

TEST_F(CaravanTest, AnUnseenBlockWithAnotherWayOnlyCausesADetour)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	narrowPassage(true);
	startFogOfWar();
	moveEnemy(passage);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*target, archer), 4);
}

TEST_F(CaravanTest, AKnownBlockIsStillRefused)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	narrowPassage(false);
	map()->getTile(passage).terrainType = ETerrainId::WATER;
	startFogOfWar();
	EXPECT_FALSE(makeCallback(owner)->estimateCaravanTravel(origin->visitablePos(), target));
	EXPECT_FALSE(handler->handleCaravanCommand(transfer()));
	EXPECT_EQ(troopCount(*origin, archer), 11);
	EXPECT_TRUE(gameState()->caravans.empty());
}

TEST_F(CaravanTest, WhatACaravanTakesFromADwellingStaysSecret)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	revealMap(enemy);
	startFogOfWar();
	ASSERT_FALSE(gameState()->sightWatch.isSeenNow(*gameState(), gameState()->getPlayerTeam(enemy)->id, firstDwelling->visitablePos()));
	const auto stockFor = [&](PlayerColor player)
	{
		return dynamic_cast<const CGDwelling &>(*makeCallback(player)->getObj(firstDwelling->id)).creatures.front().first;
	};
	SetResources treasury;
	treasury.mode = ChangeValueMode::ABSOLUTE;
	treasury.player = owner;
	treasury.res = firstDwelling->getTotalRecruitmentCost(archer, 3);
	gameState()->apply(treasury);

	CaravanCommand order;
	order.action = caravans::Action::Recruit;
	order.player = owner;
	order.destination = target->id;
	order.expectedNextId = gameState()->nextCaravanId;
	order.purchases = {{firstDwelling->id, 0, archer, 3}};
	ASSERT_TRUE(handler->handleCaravanCommand(order));
	EXPECT_EQ(stockFor(owner), 5U);
	EXPECT_EQ(stockFor(enemy), 8U);
}
}
