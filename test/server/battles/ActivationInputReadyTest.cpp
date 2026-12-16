/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTestFixture.h"
#include "BattleStartSnapshotFixture.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/gameState/ReplayLog.h"
#include "../../../lib/network/NetworkInterface.h"
#include "../../../lib/serializer/CLoadFile.h"
#include "../../../lib/serializer/GameConnection.h"
#include "../../../lib/serializer/GameConnectionProtocol.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include <fstream>

namespace
{
class Endpoint final : public INetworkConnection
{
public:
	void sendPacket(const std::vector<std::byte> &) override {}
	void setAsyncWritesEnabled(bool) override {}
	void close() override {}
};

class ActivationInputReadyTest : public BattleTestFixture
{
protected:
	/// startBattle() only applies BattleStart; no unit is active until the
	/// first round begins, so start combat before preparing its actor's input.
	void prepare(BattleSetActiveStack & pack)
	{
		startGame();
		startBattle();
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		const auto * actor = battle()->battleActiveUnit();
		ASSERT_NE(actor, nullptr) << "combat started without an active unit";
		pack.battleID = battle()->getBattleID();
		pack.stack = actor->unitId();
		pack.reason = BattleUnitTurnReason::TURN_QUEUE;
		pack.preparingActivation = true;
		gameState()->apply(pack);
	}

	BattleSetActiveStack ready(const BattleSetActiveStack & prepared) const
	{
		BattleSetActiveStack pack;
		pack.battleID = prepared.battleID;
		pack.stack = prepared.stack;
		pack.reason = BattleUnitTurnReason::ACTIVATION_READY;
		pack.readyActivationSerial = battle()->getActivationSerial();
		return pack;
	}
};
}

TEST(ActivationInputReadyProtocolTest, LegacyPacketDefaultsAndNewPacketRoundtrip)
{
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_CONSECRATED_ARMS,
		ESerializationVersion::NEW_HORIZONS_CONFLUX_SPECIALTIES, ESerializationVersion::CURRENT})
	{
		CMemorySerializer wire;
		wire.oser.version = wire.iser.version = version;
		BattleSetActiveStack sent;
		sent.battleID = BattleID(0);
		sent.stack = 7;
		sent.reason = BattleUnitTurnReason::TURN_QUEUE;
		sent.preparingActivation = version == ESerializationVersion::CURRENT;
		ASSERT_NO_THROW(wire.oser & sent);
		BattleSetActiveStack received;
		received.preparingActivation = true;
		received.readyActivationSerial = 99;
		ASSERT_NO_THROW(wire.iser & received);
		EXPECT_EQ(received.preparingActivation, sent.preparingActivation);
		EXPECT_EQ(received.readyActivationSerial, -1);
	}
}

TEST(ActivationInputReadyProtocolTest, ReadinessRefusesOlderWriterBeforePayload)
{
	BattleSetActiveStack sent;
	sent.battleID = BattleID(0);
	sent.stack = 7;
	sent.reason = BattleUnitTurnReason::ACTIVATION_READY;
	sent.readyActivationSerial = 12;
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_CONFLUX_SPECIALTIES;
	EXPECT_THROW(old.oser & sent, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	const auto payload = ReplayPackSerializer::write(sent);
	EXPECT_EQ(payload.version, ESerializationVersion::CURRENT);
	auto loaded = ReplayPackSerializer::read(payload, nullptr);
	const auto * received = dynamic_cast<const BattleSetActiveStack *>(loaded.get());
	ASSERT_NE(received, nullptr);
	EXPECT_EQ(received->readyActivationSerial, 12);
	EXPECT_EQ(received->reason, BattleUnitTurnReason::ACTIVATION_READY);
}

TEST(ActivationInputReadyProtocolTest, FileConnectionAndReplayRejectReservedEquipmentAndFuture)
{
	auto endpoint = std::make_shared<Endpoint>();
	GameConnection connection(endpoint);
	for(const int value : {1163, 1164, 1175, 1208, static_cast<int>(ESerializationVersion::CURRENT) + 1})
	{
		const auto version = static_cast<ESerializationVersion>(value);
		EXPECT_FALSE(isSupportedNewHorizonsVersion(version));
		EXPECT_THROW(connection.setSerializationVersion(version), std::runtime_error);
		std::vector<std::byte> header;
		EXPECT_THROW(gameConnectionProtocol::appendHeader(header, version), std::runtime_error);
		EXPECT_TRUE(header.empty());
		EXPECT_THROW(replayPayload::requireKnownVersion(version), std::runtime_error);
		const auto file = boost::filesystem::temp_directory_path() / boost::filesystem::unique_path("nh-version-%%%%-%%%%");
		{
			std::ofstream output(file.c_str(), std::ios::binary);
			output.write("VCMI", 4);
			output.write(reinterpret_cast<const char *>(&value), sizeof(value));
			output.write(SAVEGAME_MAGIC.data(), SAVEGAME_MAGIC.size());
		}
		EXPECT_THROW((CLoadFile(file, nullptr)), std::runtime_error);
		boost::filesystem::remove(file);
	}
	for(const int value : {static_cast<int>(ESerializationVersion::CURRENT)})
	{
		const auto version = static_cast<ESerializationVersion>(value);
		EXPECT_TRUE(isSupportedNewHorizonsVersion(version));
		EXPECT_NO_THROW(connection.setSerializationVersion(version));
		EXPECT_NO_THROW(replayPayload::requireKnownVersion(version));
		const auto file = boost::filesystem::temp_directory_path() / boost::filesystem::unique_path("nh-version-%%%%-%%%%");
		{
			std::ofstream output(file.c_str(), std::ios::binary);
			output.write("VCMI", 4);
			output.write(reinterpret_cast<const char *>(&value), sizeof(value));
			output.write(SAVEGAME_MAGIC.data(), SAVEGAME_MAGIC.size());
		}
		EXPECT_NO_THROW((CLoadFile(file, nullptr)));
		boost::filesystem::remove(file);
	}
}

TEST_F(ActivationInputReadyTest, ReadyAndDuplicateDoNotRepeatActivationOrChangeItsActor)
{
	BattleSetActiveStack prepared;
	ASSERT_NO_FATAL_FAILURE(prepare(prepared));
	const auto serial = battle()->getActivationSerial();
	const auto * actor = battle()->battleGetUnitByID(prepared.stack);
	const auto health = actor->getAvailableHealth();
	auto completed = ready(prepared);
	ASSERT_EQ(battle()->getPendingActivationInputSerial(), serial);
	ASSERT_NO_THROW(gameState()->apply(completed));
	EXPECT_EQ(battle()->getActivationSerial(), serial);
	EXPECT_EQ(battle()->getPendingActivationInputSerial(), -1);
	EXPECT_EQ(battle()->activeStack, prepared.stack);
	EXPECT_EQ(actor->getAvailableHealth(), health);
	EXPECT_THROW(gameState()->apply(completed), std::runtime_error);
	EXPECT_EQ(battle()->getActivationSerial(), serial);
	EXPECT_EQ(battle()->getPendingActivationInputSerial(), -1);
}

TEST_F(ActivationInputReadyTest, StaleAndMismatchedReadyLeavePendingStateIntact)
{
	BattleSetActiveStack prepared;
	ASSERT_NO_FATAL_FAILURE(prepare(prepared));
	const auto serial = battle()->getActivationSerial();
	auto completed = ready(prepared);
	++completed.readyActivationSerial;
	EXPECT_THROW(gameState()->apply(completed), std::runtime_error);
	EXPECT_EQ(battle()->getPendingActivationInputSerial(), serial);
	completed = ready(prepared);
	completed.stack += 10000;
	EXPECT_THROW(gameState()->apply(completed), std::runtime_error);
	EXPECT_EQ(battle()->activeStack, prepared.stack);
	EXPECT_EQ(battle()->getPendingActivationInputSerial(), serial);
	completed = ready(prepared);
	EXPECT_NO_THROW(gameState()->apply(completed));
}

TEST_F(ActivationInputReadyTest, PendingSnapshotKeepsExactlyOneInputCompletion)
{
	BattleSetActiveStack prepared;
	ASSERT_NO_FATAL_FAILURE(prepare(prepared));
	auto completed = ready(prepared);
	CGameState restoredWorld;
	restoredWorld.preInit(LIBRARY);
	CMemorySerializer world;
	world.oser & *gameState();
	world.iser.loadingGamestate = true;
	world.iser.cb = &restoredWorld;
	world.iser & restoredWorld;
	CMemorySerializer descriptors;
	battleStartFixture::writeDescriptors(*battle(), descriptors);
	descriptors.iser.cb = &restoredWorld;
	auto restored = std::make_unique<BattleInfo>(&restoredWorld);
	descriptors.iser & *restored;
	ASSERT_NO_THROW(restored->localInit());
	const auto * restoredActor = restored->battleGetUnitByID(completed.stack);
	ASSERT_NE(restoredActor, nullptr);
	ASSERT_TRUE(restoredActor->alive());
	EXPECT_EQ(restored->getPendingActivationInputSerial(), completed.readyActivationSerial);
	EXPECT_EQ(restored->getActivationSerial(), completed.readyActivationSerial);
	EXPECT_NO_THROW(restored->completeActivationInput(completed.stack, completed.readyActivationSerial));
	EXPECT_EQ(restored->getActivationSerial(), completed.readyActivationSerial);
	EXPECT_THROW(restored->completeActivationInput(completed.stack, completed.readyActivationSerial), std::runtime_error);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_CONFLUX_SPECIALTIES;
	EXPECT_THROW(battleStartFixture::writeDescriptors(*battle(), old), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
}

TEST_F(ActivationInputReadyTest, DeadPreparationCannotReleaseInputOrBlockNextActor)
{
	BattleSetActiveStack prepared;
	ASSERT_NO_FATAL_FAILURE(prepare(prepared));
	const auto stale = ready(prepared);
	BattleUnitsChanged remove;
	remove.battleID = prepared.battleID;
	remove.changedStacks.emplace_back(prepared.stack, UnitChanges::EOperation::REMOVE);
	gameState()->apply(remove);
	auto completed = stale;
	EXPECT_THROW(gameState()->apply(completed), std::runtime_error);
	const auto survivors = battle()->battleGetAllStacks(true);
	ASSERT_FALSE(survivors.empty());
	prepared.stack = survivors.front()->unitId();
	gameState()->apply(prepared);
	EXPECT_NE(battle()->getActivationSerial(), stale.readyActivationSerial);
	completed = ready(prepared);
	EXPECT_NO_THROW(gameState()->apply(completed));
	EXPECT_EQ(battle()->getPendingActivationInputSerial(), -1);
}

TEST_F(ActivationInputReadyTest, HistoricalBattleSnapshotDefaultsReadinessToIdle)
{
	BattleSetActiveStack prepared;
	ASSERT_NO_FATAL_FAILURE(prepare(prepared));
	auto completed = ready(prepared);
	gameState()->apply(completed);
	constexpr auto version = ESerializationVersion::NEW_HORIZONS_CONFLUX_SPECIALTIES;
	CMemorySerializer wire;
	wire.oser.version = wire.iser.version = version;
	battleStartFixture::writeDescriptors(*battle(), wire);
	wire.iser.cb = gameState().get();
	auto restored = std::make_unique<BattleInfo>(gameState().get());
	wire.iser & *restored;
	EXPECT_EQ(restored->getPendingActivationInputSerial(), -1);
	EXPECT_EQ(restored->getActivationSerial(), battle()->getActivationSerial());
}
