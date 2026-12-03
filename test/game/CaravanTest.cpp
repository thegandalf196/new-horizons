/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/caravan/PreparedCaravanArmy.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/CaravanPacks.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
const PlayerColor owner(0);
const PlayerColor enemy(1);
const CreatureID archer(2);
const CreatureID pikeman(0);
const int3 passage(18, 11, 0);

class CaravanTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }

	CGTownInstance * origin = nullptr;
	CGTownInstance * target = nullptr;
	CGTownInstance * thirdTown = nullptr;
	CGDwelling * firstDwelling = nullptr;
	CGDwelling * secondDwelling = nullptr;
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;

	void prepare()
	{
		const int3 originPosition(6, 10, 0);
		const int3 targetPosition(31, 11, 0);
		const int3 thirdPosition(9, 26, 0);
		const int3 firstDwellingPosition(8, 15, 0);
		const int3 secondDwellingPosition(11, 19, 0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(owner).playerActive(enemy)
			.town(originPosition, FactionID::CASTLE, owner).townGarrison({{archer, 11}})
			.town(targetPosition, FactionID::CASTLE, owner).townGarrison({})
			.town(thirdPosition, FactionID::CASTLE, owner).townGarrison({})
			.dwelling(firstDwellingPosition, MapObjectSubID(56), owner)
			.dwelling(secondDwellingPosition, MapObjectSubID(56), owner)
			.hero({27, 25, 0}, HeroTypeID(1), enemy).heroGarrison({{pikeman, 7}})
			.hero({4, 25, 0}, HeroTypeID(0), owner);
		startWithMap(std::move(builder));
		origin = expectAt<CGTownInstance>(originPosition);
		target = expectAt<CGTownInstance>(targetPosition);
		thirdTown = expectAt<CGTownInstance>(thirdPosition);
		firstDwelling = expectAt<CGDwelling>(firstDwellingPosition);
		secondDwelling = expectAt<CGDwelling>(secondDwellingPosition);
		ASSERT_NE(origin, nullptr);
		ASSERT_NE(target, nullptr);
		ASSERT_NE(thirdTown, nullptr);
		ASSERT_NE(firstDwelling, nullptr);
		ASSERT_NE(secondDwelling, nullptr);
		firstDwelling->creatures = {{8, {archer}}};
		secondDwelling->creatures = {{9, {archer, pikeman}}};
		firstDwelling->clearSlots();
		secondDwelling->clearSlots();
		revealMap(owner);
		server = std::make_unique<GameHandlerTestServer>(gameState(), owner);
		handler = std::make_unique<CGameHandler>(*server, gameState());
	}

	int troopCount(const CGTownInstance & town, CreatureID creature) const
	{
		int total = 0;
		for(const auto & [slot, stack] : town.Slots())
			if(stack->getCreatureID() == creature)
				total += stack->getCount();
		return total;
	}

	CaravanCommand transfer(int amount = 4) const
	{
		CaravanCommand order;
		order.action = caravans::Action::Transfer;
		order.player = owner;
		order.origin = origin->id;
		order.destination = target->id;
		order.expectedNextId = gameState()->nextCaravanId;
		order.transfers = {{SlotID(0), archer, amount}};
		return order;
	}

	void advanceUntilDelivered()
	{
		for(int turn = 0; turn < 20 && !gameState()->caravans.empty(); ++turn)
			handler->advanceCaravans(owner);
		EXPECT_TRUE(gameState()->caravans.empty());
	}

	void narrowPassage(bool openAlternate)
	{
		for(int y = 0; y < map()->height; ++y)
			map()->getTile({passage.x, y, 0}).terrainType = ETerrainId::WATER;
		map()->getTile(passage).terrainType = ETerrainId::GRASS;
		if(openAlternate)
			map()->getTile({passage.x, 26, 0}).terrainType = ETerrainId::GRASS;
	}

	void moveEnemy(int3 position)
	{
		const auto * hero = findHeroByOwner(enemy);
		ASSERT_NE(hero, nullptr);
		ChangeObjPos relocate;
		relocate.objid = hero->id;
		relocate.nPos = position;
		relocate.initiator = enemy;
		gameState()->apply(relocate);
		ASSERT_EQ(hero->visitablePos(), position);
	}

	void changeOwner(const CGObjectInstance & object, PlayerColor newOwner)
	{
		handler->setObjPropertyID(object.id, ObjProperty::OWNER, newOwner);
	}

	const caravans::Caravan & pending() const
	{
		return gameState()->caravans.begin()->second;
	}
};
}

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

TEST_F(CaravanTest, PartialShipmentPreservesExperienceMarchAndTrainingWithoutDuplicatingLocalTraits)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * source = origin->getStackPtr(SlotID(0));
	source->giveTotalStackExperience(115);
	source->lowerMarchLeft(7, 2800);
	newHorizonsTraining::Receipt training;
	training.drillDeadline = 9;
	training.residentRecruiter = origin->id;
	training.fieldTrained = true;
	training.admittedThroughDiplomacy(origin->id);
	source->setTrainingReceipt(training);
	auto trait = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_SPEED,
		BonusSource::OTHER, 2, BonusSourceID());
	trait->stacking = "caravan-test-portable-trait";
	source->addNewBonus(trait);
	const auto experience = source->getTotalExperience();
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(4)));
	ASSERT_EQ(pending().cargo.size(), 1u);
	const auto & cargo = *pending().cargo.front();
	EXPECT_EQ(source->getCount(), 7);
	EXPECT_EQ(source->getTotalExperience(), experience / 11 * 7);
	EXPECT_EQ(cargo.getTotalExperience(), experience - source->getTotalExperience());
	EXPECT_EQ(cargo.getMarchLeft(7), 2800);
	EXPECT_EQ(cargo.getTrainingReceipt().drillDeadline, 9);
	EXPECT_TRUE(cargo.getTrainingReceipt().recruitedBy(origin->id));
	EXPECT_FALSE(cargo.getTrainingReceipt().fieldTrained);
	EXPECT_EQ(source->getTrainingReceipt(), training);
	EXPECT_FALSE(std::ranges::any_of(cargo.getExportedBonusList(), [](const auto & bonus)
		{ return bonus->stacking == "caravan-test-portable-trait"; }));
	advanceUntilDelivered();
	const auto * delivered = target->getStackPtr(SlotID(0));
	ASSERT_NE(delivered, nullptr);
	EXPECT_EQ(delivered->getMarchLeft(7), 2800);
	EXPECT_TRUE(delivered->getTrainingReceipt().recruitedBy(origin->id));
	EXPECT_FALSE(std::ranges::any_of(delivered->getExportedBonusList(), [](const auto & bonus)
		{ return bonus->stacking == "caravan-test-portable-trait"; }));
}

TEST_F(CaravanTest, DeliveryTrainingConflictLeavesEarlierCargoAndDestinationUntouched)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->setCreature(SlotID(0), archer, 3);
	newHorizonsTraining::Receipt first;
	first.residentRecruiter = origin->id;
	first.fieldPending = true;
	target->getStackPtr(SlotID(0))->setTrainingReceipt(first);
	caravans::Caravan cargo;
	cargo.cargo.push_back(std::make_unique<CStackInstance>(gameState().get(), pikeman, 2));
	cargo.cargo.push_back(std::make_unique<CStackInstance>(gameState().get(), archer, 4));
	newHorizonsTraining::Receipt conflicting;
	conflicting.residentRecruiter = thirdTown->id;
	conflicting.fieldPending = true;
	cargo.cargo.back()->setTrainingReceipt(conflicting);
	const auto before = gameState()->saveToMemory();
	const auto * firstCargo = cargo.cargo.front().get();
	const std::array<SlotID, 2> slots{SlotID(1), SlotID(0)};
	EXPECT_THROW(caravans::PreparedCaravanArmy::deliver(*target, cargo, slots), std::runtime_error);
	EXPECT_EQ(gameState()->saveToMemory(), before);
	ASSERT_EQ(cargo.cargo.size(), 2u);
	EXPECT_EQ(cargo.cargo.front().get(), firstCargo);
	EXPECT_EQ(firstCargo->getArmy(), nullptr);
	EXPECT_EQ(cargo.cargo.back()->getTrainingReceipt(), conflicting);
}

TEST_F(CaravanTest, WholeShipmentRetainsOwnedLocalTraitsAtDelivery)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * source = origin->getStackPtr(SlotID(0));
	auto trait = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_SPEED,
		BonusSource::OTHER, 2, BonusSourceID());
	trait->stacking = "caravan-test-whole-stack-trait";
	source->addNewBonus(trait);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(11)));
	ASSERT_EQ(pending().cargo.front().get(), source);
	advanceUntilDelivered();
	ASSERT_EQ(target->getStackPtr(SlotID(0)), source);
	EXPECT_TRUE(std::ranges::any_of(source->getExportedBonusList(), [](const auto & bonus)
		{ return bonus->stacking == "caravan-test-whole-stack-trait"; }));
}

TEST_F(CaravanTest, RemovingPropagatedKnowledgeClampsHeroPoolsInPreparedCommit)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * hero = expectAt<CGHeroInstance>({4, 25, 0});
	ASSERT_NE(hero, nullptr);
	const auto ordinaryKnowledge = hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE);
	auto knowledge = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL,
		BonusSource::OTHER, 100, BonusSourceID(), BonusSubtypeID(PrimarySkill::KNOWLEDGE));
	knowledge->propagator = std::make_shared<CPropagatorNodeType>(BonusNodeType::PLAYER);
	origin->getStackPtr(SlotID(0))->addNewBonus(knowledge);
	ASSERT_GT(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), ordinaryKnowledge);
	hero->initializeSpellPoints(hero->manaLimit());
	const auto before = hero->getNormalSpellPoints();
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(11)));
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), ordinaryKnowledge);
	EXPECT_LT(hero->getNormalSpellPoints(), before);
	EXPECT_EQ(hero->getNormalSpellPoints(), hero->manaLimit());
	advanceUntilDelivered();
	EXPECT_GT(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), ordinaryKnowledge);
	EXPECT_LT(hero->getNormalSpellPoints(), hero->manaLimit());
}
