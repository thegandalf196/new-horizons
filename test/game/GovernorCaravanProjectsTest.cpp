/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "CaravanTestFixture.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameSettings.h"
#include "../../lib/caravan/GovernorCaravanProjects.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
using newHorizonsGovernors::ProjectType;

class GovernorCaravanProjectsTest : public caravanTest::CaravanTest
{
protected:
	CGHeroInstance * governor = nullptr;
	bool inferno = false;

	void mapLoaded(CMap * loaded) override
	{
		caravanTest::CaravanTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		JsonNode rules;
		rules["projectTrackVersion"].Integer() = 2;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}

	void prepareSupported()
	{
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
		if(inferno)
		{
			TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
			builder.size(36).playerActive(caravanTest::owner).playerActive(caravanTest::enemy)
				.town({6, 10, 0}, FactionID::INFERNO, caravanTest::owner).townGarrison({{caravanTest::archer, 11}})
				.town({31, 11, 0}, FactionID::INFERNO, caravanTest::owner).townGarrison({})
				.hero({4, 25, 0}, HeroTypeID(0), caravanTest::owner)
				.hero({27, 25, 0}, HeroTypeID(1), caravanTest::enemy);
			startWithMap(std::move(builder));
			origin = expectAt<CGTownInstance>({6, 10, 0});
			target = expectAt<CGTownInstance>({31, 11, 0});
			ASSERT_TRUE(origin && target);
			origin->addBuilding(BuildingID::SPECIAL_3);
			target->addBuilding(BuildingID::SPECIAL_3);
			revealMap(caravanTest::owner);
			server = std::make_unique<GameHandlerTestServer>(gameState(), caravanTest::owner);
			handler = std::make_unique<CGameHandler>(*server, gameState());
		}
		else
		{
			ASSERT_NO_FATAL_FAILURE(prepare());
			origin->addBuilding(BuildingID::SPECIAL_2);
		}
		governor = findHeroByOwner(caravanTest::owner);
		ASSERT_NE(governor, nullptr);
		handler->changeObjPos(governor->id, origin->visitablePos(), caravanTest::owner);
		origin->setVisitingHero(governor);
		handler->turnOrder->addPlayer(caravanTest::owner);
		handler->turnOrder->addPlayer(caravanTest::enemy);
		handler->turnOrder->onGameStarted();
		ASSERT_TRUE(handler->assignTownSteward(origin->id, governor->id, caravanTest::owner));
	}

	void setRank(ProjectType type, int rank)
	{
		map()->storeGovernorProjectRank(type, origin->id, rank);
	}
};

class GovernorGateRelayTest : public GovernorCaravanProjectsTest
{
protected:
	GovernorGateRelayTest() { inferno = true; }
};
}

TEST_F(GovernorCaravanProjectsTest, ClaimsAndGovernorPresenceBoundTheTerrainPenaltyAndRankFiveRemovesOnlyThePenalty)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	const int3 inside = origin->visitablePos() + int3(1, 0, 0);
	ASSERT_EQ(map()->governorJurisdictionTown(inside), origin->id);
	map()->getTile(inside).terrainType = ETerrainId::SAND;
	setRank(ProjectType::DESERT_WAYSTATIONS, 1);
	EXPECT_EQ(caravans::governorTerrainCost(*gameState(), origin->id, caravanTest::owner, inside, 180, 100), 164);
	setRank(ProjectType::DESERT_WAYSTATIONS, 5);
	EXPECT_EQ(caravans::governorTerrainCost(*gameState(), origin->id, caravanTest::owner, inside, 180, 100), 100);
	EXPECT_EQ(caravans::governorTerrainCost(*gameState(), origin->id, caravanTest::enemy, inside, 180, 100), 180);
	EXPECT_EQ(caravans::governorTerrainCost(*gameState(), origin->id, caravanTest::owner, inside, 67, 67), 67);
	map()->getTile(inside).terrainType = ETerrainId::SNOW;
	setRank(ProjectType::SNOW_ROADS, 3);
	EXPECT_EQ(caravans::governorTerrainCost(*gameState(), origin->id, caravanTest::owner, inside, 140, 100), 116);
	const int3 outside(25, 25, 0);
	map()->getTile(outside).terrainType = ETerrainId::SAND;
	EXPECT_EQ(caravans::governorTerrainCost(*gameState(), origin->id, caravanTest::owner, outside, 180, 100), 180);
	origin->setVisitingHero(nullptr);
	handler->changeObjPos(governor->id, outside, caravanTest::owner);
	EXPECT_EQ(caravans::governorTerrainCost(*gameState(), origin->id, caravanTest::owner, inside, 140, 100), 140);
}

TEST_F(GovernorCaravanProjectsTest, ExactEstimateMatchesActualDispatchAndStablesRaiseTheDailyAllowance)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::RELAY_STABLES, 5);
	CCallback callback(gameState(), caravanTest::owner, nullptr);
	const auto estimate = callback.estimateCaravanTravel(origin->visitablePos(), target);
	ASSERT_TRUE(estimate);
	EXPECT_TRUE(gameState()->caravanGovernorDispatches.empty());
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	EXPECT_EQ(pending().remainingDays, estimate->days);
	EXPECT_EQ(pending().governorSponsor, origin->id);
	EXPECT_EQ(caravans::governorDailyMovement(*gameState(), pending()), gameState()->getCaravanSettings().dailyMovement + 250);
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).supported, 1);
	const caravans::Journey supported = pending();
	origin->removeBuilding(BuildingID::SPECIAL_2);
	EXPECT_EQ(caravans::governorDailyMovement(*gameState(), supported), gameState()->getCaravanSettings().dailyMovement);
}

TEST_F(GovernorCaravanProjectsTest, CompletedDispatchesKeepTheirWeeklyUseAndFailedOrdersConsumeNothing)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::RELAY_STABLES, 1);
	auto invalid = transfer(100);
	EXPECT_FALSE(handler->handleCaravanCommand(invalid));
	EXPECT_TRUE(gameState()->caravanGovernorDispatches.empty());
	for(int count = 0; count < 3; ++count)
	{
		ASSERT_TRUE(handler->handleCaravanCommand(transfer(1)));
		const auto & latest = gameState()->caravans.rbegin()->second;
		EXPECT_EQ(latest.hasGovernorSupport(), count < 2);
	}
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).supported, 2);
	ASSERT_NO_FATAL_FAILURE(advanceUntilDelivered());
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).supported, 2);
	// TinyMap begins at day zero. Day eight is the first dawn of week two.
	gameState()->day = gameState()->getCalendar().getDaysInWeek() + 1;
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(1)));
	EXPECT_TRUE(pending().hasGovernorSupport());
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).supported, 1);
}

TEST_F(GovernorCaravanProjectsTest, ForgedSponsorRefusesBeforeArmyAndWeeklyStateChange)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::RELAY_STABLES, 1);
	CaravanUpdate update;
	update.type = caravans::Update::Transfer;
	caravans::Journey journey;
	journey.id = gameState()->nextCaravanId;
	journey.owner = caravanTest::owner;
	journey.origin = origin->id;
	journey.destination = target->id;
	journey.destinationOwner = caravanTest::owner;
	journey.position = origin->visitablePos();
	journey.remainingDays = 2;
	journey.governorSponsor = thirdTown->id;
	journey.governorSupportWeek = 0;
	update.journeys.push_back(journey);
	update.transfers = {{SlotID(0), caravanTest::archer, 1}};
	const int before = troopCount(*origin, caravanTest::archer);
	EXPECT_THROW(gameState()->apply(update), std::runtime_error);
	EXPECT_EQ(troopCount(*origin, caravanTest::archer), before);
	EXPECT_TRUE(gameState()->caravanGovernorDispatches.empty());
	EXPECT_TRUE(gameState()->caravans.empty());
}

TEST_F(GovernorCaravanProjectsTest, SaveReloadRetainsWeeklyReceiptsAndOldWritersRefuseTheirLoss)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::RELAY_STABLES, 2);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored->caravanGovernorDispatches, gameState()->caravanGovernorDispatches);
	ASSERT_EQ(restored->caravans.size(), 1u);
	EXPECT_EQ(static_cast<const caravans::Journey &>(restored->caravans.begin()->second),
		static_cast<const caravans::Journey &>(pending()));
	CMemorySerializer wire;
	wire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(wire.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(wire.extractBuffer().empty());
}

TEST_F(GovernorCaravanProjectsTest, AClaimedDwellingUsesItsOwnGoverningTownAndCaptureRejectsAnotherPurchase)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::RELAY_STABLES, 1);
	ASSERT_EQ(map()->governorJurisdictionTown(firstDwelling->visitablePos()), origin->id);
	ASSERT_NE(map()->governorJurisdictionTown(firstDwelling->visitablePos()), target->id);
	CaravanCommand command;
	command.action = caravans::Action::Recruit;
	command.player = caravanTest::owner;
	command.destination = target->id;
	command.expectedNextId = gameState()->nextCaravanId;
	command.purchases = {{firstDwelling->id, 0, caravanTest::archer, 1}};
	ASSERT_TRUE(handler->handleCaravanCommand(command));
	EXPECT_EQ(pending().governorSponsor, origin->id);
	EXPECT_EQ(firstDwelling->creatures[0].first, 7u);
	const auto reservations = gameState()->caravanGovernorDispatches;
	changeOwner(*firstDwelling, caravanTest::enemy);
	command.expectedNextId = gameState()->nextCaravanId;
	EXPECT_FALSE(handler->handleCaravanCommand(command));
	EXPECT_EQ(gameState()->caravanGovernorDispatches, reservations);
	EXPECT_EQ(firstDwelling->creatures[0].first, 7u);
}

TEST_F(GovernorCaravanProjectsTest, CaptureDoesNotResetTheTownWeeklyCapacityAndMalformedSavedSupportIsRejected)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::RELAY_STABLES, 1);
	gameState()->caravanGovernorDispatches[origin->id] = {caravanTest::enemy, 0, 2, 0};
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	EXPECT_FALSE(pending().hasGovernorSupport());
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).supported, 2);
	auto & journey = gameState()->caravans.begin()->second;
	journey.governorSponsor = origin->id;
	journey.governorSupportWeek = 1;
	EXPECT_THROW(gameState()->validateCaravanState(), std::runtime_error);
	journey.governorSupportWeek = 0;
	journey.governorSponsor = ObjectInstanceID(100000);
	EXPECT_THROW(gameState()->validateCaravanState(), std::runtime_error);
}

TEST_F(GovernorGateRelayTest, PaidRelayUsesOneChargeAndDeliversAcrossBlockedTerrainAtTheNextDawn)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	ASSERT_TRUE(origin->hasBuilt(BuildingSubID::CASTLE_GATE));
	ASSERT_TRUE(target->hasBuilt(BuildingSubID::CASTLE_GATE));
	setRank(ProjectType::GATE_RELAY, 1);
	narrowPassage(false);
	map()->getTile(caravanTest::passage).terrainType = ETerrainId::WATER;
	CCallback callback(gameState(), caravanTest::owner, nullptr);
	const auto estimate = callback.estimateCaravanTravel(origin->visitablePos(), target);
	ASSERT_TRUE(estimate);
	EXPECT_EQ(estimate->days, 1);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	EXPECT_TRUE(pending().governorGateRelay);
	EXPECT_EQ(troopCount(*target, caravanTest::archer), 0);
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).gates, 1);
	CaravanCommand redundant;
	redundant.action = caravans::Action::Redirect;
	redundant.player = caravanTest::owner;
	redundant.id = pending().id;
	redundant.destination = target->id;
	redundant.expectedJourney = pending();
	EXPECT_FALSE(handler->handleCaravanCommand(redundant));
	EXPECT_TRUE(pending().governorGateRelay);
	const auto before = gameState()->caravanGovernorDispatches;
	EXPECT_FALSE(handler->handleCaravanCommand(transfer(1)));
	EXPECT_EQ(gameState()->caravanGovernorDispatches, before);
	handler->advanceCaravans(caravanTest::owner);
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_EQ(troopCount(*target, caravanTest::archer), 4);
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).gates, 1);
}

TEST_F(GovernorGateRelayTest, CapturedGateDestinationSuspendsTheJourneyAndPreservesItsCargo)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::GATE_RELAY, 1);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer()));
	ASSERT_TRUE(pending().governorGateRelay);
	changeOwner(*target, caravanTest::enemy);
	handler->advanceCaravans(caravanTest::owner);
	ASSERT_EQ(gameState()->caravans.size(), 1u);
	EXPECT_EQ(pending().status, caravans::Status::AwaitingRedirection);
	EXPECT_EQ(pending().cargo.front()->getCount(), 4);
	EXPECT_EQ(gameState()->caravanGovernorDispatches.at(origin->id).gates, 1);
}

TEST_F(GovernorGateRelayTest, BothWorkingOwnedGatesAreRequiredForTheTeleport)
{
	ASSERT_NO_FATAL_FAILURE(prepareSupported());
	setRank(ProjectType::GATE_RELAY, 2);
	narrowPassage(false);
	map()->getTile(caravanTest::passage).terrainType = ETerrainId::WATER;
	target->removeBuilding(BuildingID::SPECIAL_3);
	EXPECT_FALSE(handler->handleCaravanCommand(transfer()));
	EXPECT_TRUE(gameState()->caravanGovernorDispatches.empty());
	target->addBuilding(BuildingID::SPECIAL_3);
	changeOwner(*target, caravanTest::enemy);
	EXPECT_FALSE(handler->handleCaravanCommand(transfer()));
	EXPECT_TRUE(gameState()->caravanGovernorDispatches.empty());
}

TEST(GovernorCaravanSerialization, OlderPacketAndContainerWritersRefuseBeforeTheirPrefixes)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	caravans::Journey journey;
	journey.governorSponsor = ObjectInstanceID(0);
	journey.governorSupportWeek = 0;
	CaravanCommand command;
	command.expectedJourney = journey;
	CMemorySerializer commandWire;
	commandWire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(commandWire.oser & command, std::runtime_error);
	EXPECT_TRUE(commandWire.extractBuffer().empty());
	CaravanUpdate update;
	update.journeys.push_back(journey);
	CMemorySerializer updateWire;
	updateWire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(updateWire.oser & update, std::runtime_error);
	EXPECT_TRUE(updateWire.extractBuffer().empty());
	caravans::Settings settings;
	uint32_t nextId = 2;
	std::map<uint32_t, caravans::Caravan> active;
	static_cast<caravans::Journey &>(active.try_emplace(1).first->second) = journey;
	caravans::GovernorDispatchState receipts;
	CMemorySerializer stateWire;
	stateWire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(caravans::serializeState(stateWire.oser, settings, nextId, active, receipts), std::runtime_error);
	EXPECT_TRUE(stateWire.extractBuffer().empty());
}
