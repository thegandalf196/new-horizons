/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../OriginalDataRequirement.h"
#include "../ReleasedEstatesCaptures.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/caravan/CaravanDelivery.h"
#include "../../lib/GameSettings.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/networkPacks/CaravanPacks.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace
{
class CaravanStateTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
	bool customRules = false;
	bool historicalRules = false;

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		if(historicalRules)
		{
			loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(false));
			loaded->overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
			JsonNode governorRules;
			governorRules.Struct();
			loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, governorRules);
			testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded);
		}
		if(customRules || historicalRules)
		{
			JsonNode rules;
			rules["enabled"].Bool() = false;
			rules["dailyMovement"].Integer() = historicalRules ? caravans::DEFAULT_DAILY_MOVEMENT : 900;
			loaded->overrideGameSetting(EGameSettings::CARAVANS_RULES, rules);
		}
	}

	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0))
			.hero({8, 8, 0}, HeroTypeID(0), PlayerColor(0))
			.town({9, 13, 0}, FactionID::CASTLE, PlayerColor(0))
			.town({25, 25, 0}, FactionID::CASTLE, PlayerColor(0));
		startWithMap(std::move(builder));
		map()->registerMapStrings();
	}
};
}

TEST_F(CaravanStateTest, ReplicaTransferAndWorldRoundTripPreserveCargoAndPosition)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto state = gameState();
	const auto towns = state->getMap().getObjects<CGTownInstance>();
	ASSERT_EQ(towns.size(), 2u);
	auto * origin = towns[0];
	const auto * target = towns[1];
	const auto creature = CreatureID(CreatureID::decode("core:pikeman"));
	origin->setCreature(SlotID(0), creature, 12);
	newHorizonsTraining::Receipt training;
	training.drillDeadline = 8;
	origin->getStackPtr(SlotID(0))->setTrainingReceipt(training);

	CGameState replica;
	replica.preInit(LIBRARY);
	replica.loadFromMemory(state->saveToMemory());

	CaravanUpdate dispatch;
	dispatch.type = caravans::Update::Transfer;
	caravans::Journey journey;
	journey.id = 1;
	journey.owner = PlayerColor(0);
	journey.origin = origin->id;
	journey.destination = target->id;
	journey.destinationOwner = target->getOwner();
	journey.originName = "Origin";
	journey.position = origin->visitablePos();
	journey.remainingDays = 3;
	dispatch.journeys.push_back(journey);
	dispatch.transfers.push_back({SlotID(0), creature, 7});
	const auto dispatchWire = ReplayPackSerializer::write(dispatch);

	state->apply(dispatch);
	auto decoded = ReplayPackSerializer::read(dispatchWire, &replica);
	auto * replicaDispatch = dynamic_cast<CaravanUpdate *>(decoded.get());
	ASSERT_NE(replicaDispatch, nullptr);
	replica.apply(*replicaDispatch);
	EXPECT_EQ(replica.getTown(origin->id)->getStackCount(SlotID(0)), 5);
	EXPECT_THROW(replica.apply(*replicaDispatch), std::runtime_error);
	EXPECT_EQ(replica.getTown(origin->id)->getStackCount(SlotID(0)), 5);
	ASSERT_EQ(replica.caravans.size(), 1u);
	EXPECT_EQ(replica.caravans.at(1).cargo.front()->getCount(), 7);

	// Cross a low-word carry with a nonzero upper word in both replay and world snapshots.
	constexpr uint64_t beforeRevision = (uint64_t{0x12345678} << 32) | uint64_t{0xffffffff};
	journey.revision = beforeRevision;
	state->caravans.at(1).revision = beforeRevision;
	replica.caravans.at(1).revision = beforeRevision;
	CaravanUpdate progress;
	progress.journeys.push_back(journey);
	progress.previousJourneys.push_back(journey);
	++progress.journeys.front().revision;
	progress.journeys.front().position = {15, 15, 0};
	progress.journeys.front().travelled = 840;
	progress.journeys.front().status = caravans::Status::Blocked;
	progress.journeys.front().remainingDays = -1;
	const auto progressWire = ReplayPackSerializer::write(progress);
	auto readProgress = ReplayPackSerializer::read(progressWire, &replica);
	auto * replicaProgress = dynamic_cast<CaravanUpdate *>(readProgress.get());
	ASSERT_NE(replicaProgress, nullptr);
	ASSERT_EQ(replicaProgress->previousJourneys.size(), 1u);
	ASSERT_EQ(replicaProgress->journeys.size(), 1u);
	EXPECT_EQ(replicaProgress->previousJourneys.front().revision, beforeRevision);
	EXPECT_EQ(replicaProgress->journeys.front().revision, beforeRevision + 1);
	replica.apply(*replicaProgress);
	EXPECT_EQ(replica.caravans.at(1).revision, beforeRevision + 1);
	state->apply(progress);
	EXPECT_THROW(state->apply(progress), std::runtime_error);
	EXPECT_EQ(state->caravans.at(1).position, int3(15, 15, 0));

	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(state->saveToMemory());
	EXPECT_EQ(restored.nextCaravanId, 2u);
	ASSERT_EQ(restored.caravans.size(), 1u);
	const auto & caravan = restored.caravans.at(1);
	EXPECT_EQ(caravan.position, int3(15, 15, 0));
	EXPECT_EQ(caravan.destination, target->id);
	EXPECT_EQ(caravan.status, caravans::Status::Blocked);
	EXPECT_EQ(caravan.travelled, 840u);
	EXPECT_EQ(caravan.revision, beforeRevision + 1);
	ASSERT_EQ(caravan.cargo.size(), 1u);
	EXPECT_EQ(caravan.cargo.front()->getCreatureID(), creature);
	EXPECT_EQ(caravan.cargo.front()->getCount(), 7);
	EXPECT_EQ(caravan.cargo.front()->getTrainingReceipt(), training);
	EXPECT_EQ(caravan.cargo.front()->getArmy(), nullptr);
	EXPECT_EQ(restored.getTown(origin->id)->getStackCount(SlotID(0)), 5);

	CaravanUpdate delivery;
	delivery.type = caravans::Update::Deliver;
	delivery.journeys.push_back(caravan);
	delivery.previousJourneys.push_back(caravan);
	++delivery.journeys.front().revision;
	delivery.journeys.front().position = target->visitablePos();
	const auto placements = caravans::planDelivery(caravan, *restored.getTown(target->id));
	ASSERT_TRUE(placements.has_value());
	delivery.deliverySlots = *placements;
	const auto deliveredSlot = delivery.deliverySlots.front();
	const auto beforeDelivery = restored.getTown(target->id)->getStackCount(deliveredSlot);
	restored.apply(delivery);
	EXPECT_TRUE(restored.caravans.empty());
	EXPECT_EQ(restored.nextCaravanId, 2u);
	EXPECT_EQ(restored.getTown(target->id)->getStackCount(deliveredSlot), beforeDelivery + 7);

	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE;
	EXPECT_THROW(old.oser & restored, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}

TEST_F(CaravanStateTest, Beta12WorldLoadsWithDisabledCaravansAndAnEmptyList)
{
	historicalRules = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	useHistoricalTavernPrices();
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE;
	old.oser & *gameState();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadReplaySnapshot({old.extractBuffer(), ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE});
	EXPECT_EQ(restored.nextCaravanId, 1u);
	EXPECT_TRUE(restored.caravans.empty());
	EXPECT_FALSE(restored.getCaravanSettings().enabled);
	EXPECT_EQ(restored.getMap().getObjects<CGTownInstance>().size(), 2u);
}

TEST_F(CaravanStateTest, WorldCapturesCustomEnableSwitchAndDailyAllowance)
{
	customRules = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto & rules = gameState()->getCaravanSettings();
	EXPECT_FALSE(rules.enabled);
	EXPECT_EQ(rules.dailyMovement, 900);
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored.getCaravanSettings(), rules);
}

TEST_F(CaravanStateTest, EnabledEmptyWorldRefusesBeta12WriterBeforePrefix)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(gameState()->getCaravanSettings().enabled);
	ASSERT_TRUE(gameState()->caravans.empty());
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE;
	EXPECT_THROW(old.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}

TEST_F(CaravanStateTest, IssuedIdentifierRemainsProtectedAfterCargoIsGone)
{
	historicalRules = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	useHistoricalTavernPrices();
	CMemorySerializer initial;
	initial.oser.version = ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE;
	ASSERT_NO_THROW(initial.oser & *gameState());
	EXPECT_FALSE(initial.extractBuffer().empty());
	gameState()->nextCaravanId = 2;
	ASSERT_TRUE(gameState()->caravans.empty());
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE;
	EXPECT_THROW(old.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}

TEST_F(CaravanStateTest, CustomDisabledMovementRefusesBeta12WriterBeforePrefix)
{
	customRules = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_FALSE(gameState()->getCaravanSettings().enabled);
	ASSERT_EQ(gameState()->getCaravanSettings().dailyMovement, 900);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE;
	EXPECT_THROW(old.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}

TEST(CaravanSerialization, HistoricalLoadClearsReusedRulesCounterAndJourneys)
{
	caravans::Settings settings;
	settings.dailyMovement = 900;
	uint32_t nextId = 42;
	std::map<uint32_t, caravans::Caravan> journeys;
	journeys.try_emplace(41);
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_CONSECRATED_ARMS,
		ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE})
	{
		SCOPED_TRACE(static_cast<int>(version));
		settings.enabled = true;
		settings.dailyMovement = 900;
		nextId = 42;
		journeys.try_emplace(41);
		CMemorySerializer old;
		old.iser.version = version;
		caravans::GovernorDispatchState governorDispatches;
		caravans::serializeState(old.iser, settings, nextId, journeys, governorDispatches);
		EXPECT_FALSE(settings.enabled);
		EXPECT_EQ(settings.dailyMovement, caravans::DEFAULT_DAILY_MOVEMENT);
		EXPECT_EQ(nextId, 1u);
		EXPECT_TRUE(journeys.empty());
	}
}

namespace
{
template<typename Packet> void expectHistoricalPacketRefusal()
{
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_CONSECRATED_ARMS,
		ESerializationVersion::NEW_HORIZONS_BATTLE_STALEMATE})
	{
		SCOPED_TRACE(static_cast<int>(version));
		Packet packet;
		CMemorySerializer old;
		old.oser.version = old.iser.version = version;
		EXPECT_THROW(packet.serialize(old.oser), std::runtime_error);
		EXPECT_TRUE(old.extractBuffer().empty());
		EXPECT_THROW(packet.serialize(old.iser), std::runtime_error);
		EXPECT_TRUE(old.extractBuffer().empty());
	}
}
}

TEST(CaravanSerialization, CommandsRefuseHistoricalReadersAndWritersBeforeFields)
{
	expectHistoricalPacketRefusal<CaravanCommand>();
}

TEST(CaravanSerialization, UpdatesRefuseHistoricalReadersAndWritersBeforeFields)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	expectHistoricalPacketRefusal<CaravanUpdate>();
}
