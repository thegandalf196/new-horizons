/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/RememberedMap.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/CaravanPacks.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/network/NetworkContextOperations.h"
#include "../../lib/serializer/GameConnection.h"
#include "../../server/CGameHandler.h"
#include "../../server/CVCMIServer.h"
#include <boost/asio/post.hpp>
#include <boost/asio/executor_work_guard.hpp>
#include <optional>

namespace
{
class CaravanPublicationTest : public TinyMapGameTest, public INetworkClientListener
{
protected:
	Services * gameServices() override { return LIBRARY; }
	std::unique_ptr<CVCMIServer> authority;
	std::unique_ptr<INetworkHandler> clientNetwork;
	NetworkConnectionPtr clientEndpoint;
	std::unique_ptr<GameConnection> clientConnection;
	std::optional<boost::asio::executor_work_guard<NetworkContext::executor_type>> receiverWork;
	std::vector<CaravanUpdate> receivedUpdates;
	size_t deliveredFrames = 0;
	void onConnectionEstablished(const NetworkConnectionPtr & endpoint) override
	{
		clientEndpoint = endpoint;
		clientConnection = std::make_unique<GameConnection>(endpoint);
		clientConnection->setCallback(*gameState());
	}
	void onConnectionFailed(const std::string & message) override { throw std::runtime_error(message); }
	void onDisconnected(const NetworkConnectionPtr &, const std::string &) override {}
	void onPacketReceived(const NetworkConnectionPtr & endpoint, const std::vector<std::byte> & bytes) override
	{
		if(endpoint != clientEndpoint) throw std::runtime_error("Wrong caravan receiver endpoint");
		auto decoded = clientConnection->retrievePack(bytes);
		const auto * update = dynamic_cast<const CaravanUpdate *>(decoded.get());
		if(!update) throw std::runtime_error("Unexpected caravan publication packet");
		receivedUpdates.push_back(*update);
		++deliveredFrames;
	}
	void drainReceiver()
	{
		clientNetwork->getContext().restart();
		networkContextOperations::poll(clientNetwork->getContext());
		EXPECT_FALSE(clientNetwork->getContext().stopped());
	}

	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0))
			.town({6, 10, 0}, FactionID::CASTLE, PlayerColor(0))
			.townGarrison({{CreatureID(2), 11}})
			.town({31, 11, 0}, FactionID::CASTLE, PlayerColor(0)).townGarrison({})
			.playerActive(PlayerColor(1)).town({31, 32, 0}, FactionID::CASTLE, PlayerColor(1))
			.dwelling({15, 11, 0}, MapObjectSubID(0), PlayerColor(0));
		startWithMap(std::move(builder));
		revealMap(PlayerColor(0));
		authority = std::make_unique<CVCMIServer>(0, true);
		authority->prepare(false, false);
		clientNetwork = INetworkHandler::createHandler();
		receiverWork.emplace(clientNetwork->getContext().get_executor());
		clientNetwork->createInternalConnection(*this, authority->getNetworkServer());
		drainReceiver();
		ASSERT_EQ(authority->activeConnections.size(), 1);
		authority->gh = std::make_shared<CGameHandler>(*authority, gameState());
		gameState()->replayLog.configure(true, 2);
	}

	template<typename Action> void onAuthority(Action action)
	{
		std::exception_ptr failure;
		auto & context = authority->getNetworkHandler().getContext();
		boost::asio::post(context, [&]
		{
			try { action(); }
			catch(...) { failure = std::current_exception(); }
		});
		context.restart();
		networkContextOperations::poll(context);
		if(failure) std::rethrow_exception(failure);
	}
	void TearDown() override
	{
		if(authority) authority->stop();
		receiverWork.reset();
		authority.reset();
		clientConnection.reset();
		clientEndpoint.reset();
		clientNetwork.reset();
		TinyMapGameTest::TearDown();
	}
};

TEST_F(CaravanPublicationTest, RejectedAuthorityReceiptDoesNotRecordReplayOrMutateWorld)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CaravanUpdate invalid;
	const auto nextId = gameState()->nextCaravanId;
	bool rejected = false;
	onAuthority([&]
	{
		try
		{
			authority->applyPack(invalid);
			ADD_FAILURE() << "Empty caravan receipt was accepted";
		}
		catch(const std::runtime_error & error)
		{
			rejected = true;
			EXPECT_STREQ(error.what(), "Invalid or disabled caravan transaction");
		}
	});
	EXPECT_TRUE(rejected);
	drainReceiver();
	EXPECT_EQ(deliveredFrames, 0);
	EXPECT_TRUE(receivedUpdates.empty());
	EXPECT_EQ(gameState()->nextCaravanId, nextId);
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_TRUE(gameState()->replayLog.getChapters().empty());
}

TEST_F(CaravanPublicationTest, AffinityMatchesOnlyThePolledContextAndEndsWhenPollingReturns)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto & context = authority->getNetworkHandler().getContext();
	NetworkContext unrelated;
	EXPECT_FALSE(networkContextOperations::isRunningInThisThread(context));
	bool entered = false;
	onAuthority([&]
	{
		entered = true;
		EXPECT_TRUE(networkContextOperations::isRunningInThisThread(context));
		EXPECT_FALSE(networkContextOperations::isRunningInThisThread(unrelated));
	});
	EXPECT_TRUE(entered);
	EXPECT_FALSE(networkContextOperations::isRunningInThisThread(context));
}

TEST_F(CaravanPublicationTest, AcceptedCommandAppliesAndRecordsExactlyOnce)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * origin = expectAt<CGTownInstance>({6, 10, 0});
	auto * target = expectAt<CGTownInstance>({31, 11, 0});
	ASSERT_NE(origin, nullptr);
	ASSERT_NE(target, nullptr);
	CaravanCommand command;
	command.action = caravans::Action::Transfer;
	command.player = PlayerColor(0);
	command.origin = origin->id;
	command.destination = target->id;
	command.expectedNextId = gameState()->nextCaravanId;
	command.transfers = {{SlotID(0), CreatureID(2), 4}};
	bool accepted = false;
	EXPECT_NO_THROW(onAuthority([&] { accepted = authority->gh->handleCaravanCommand(command); }));
	ASSERT_TRUE(accepted);
	drainReceiver();
	EXPECT_EQ(deliveredFrames, 1);
	ASSERT_EQ(receivedUpdates.size(), 1);
	const auto & received = receivedUpdates.front();
	EXPECT_EQ(received.type, caravans::Update::Transfer);
	ASSERT_EQ(received.journeys.size(), 1);
	EXPECT_EQ(received.journeys.front().origin, command.origin);
	EXPECT_EQ(received.journeys.front().destination, command.destination);
	ASSERT_EQ(received.transfers.size(), command.transfers.size());
	EXPECT_EQ(received.transfers.front().slot, command.transfers.front().slot);
	EXPECT_EQ(received.transfers.front().creature, command.transfers.front().creature);
	EXPECT_EQ(received.transfers.front().count, command.transfers.front().count);
	ASSERT_EQ(gameState()->caravans.size(), 1);
	EXPECT_EQ(received.journeys.front(),
		static_cast<const caravans::Journey &>(gameState()->caravans.begin()->second));
	EXPECT_EQ(origin->getStackCount(SlotID(0)), 7);
	ASSERT_EQ(gameState()->replayLog.getChapters().size(), 1);
	EXPECT_EQ(gameState()->replayLog.getChapters().front().packs.size(), 1);
}

TEST_F(CaravanPublicationTest, ARivalDoesNotLearnWhatACaravanTookOutOfSight)
{
	const PlayerColor sender(0);
	const PlayerColor rival(1);
	ASSERT_NO_FATAL_FAILURE(prepare());
	revealMap(rival);
	auto * dwelling = expectAt<CGDwelling>({15, 11, 0});
	ASSERT_NE(dwelling, nullptr);
	ASSERT_FALSE(dwelling->creatures.empty());
	ASSERT_FALSE(dwelling->creatures.front().second.empty());
	const auto creature = dwelling->creatures.front().second.front();
	dwelling->creatures.front().first = 9;
	gameState()->sightWatch.start(*gameState(), SightWatch::Stage::CONCEAL);
	gameState()->rememberedObjects.start(*gameState());
	gameState()->actingPlayers = {sender};
	const auto remembered = [&]
	{
		const auto & map = gameState()->rememberedObjects.mapOf(gameState()->players.at(rival).team);
		return dynamic_cast<const CGDwelling *>(map.getObjInstance(dwelling->id))->creatures.front().first;
	};
	ASSERT_EQ(remembered(), 9);

	SetResources treasury;
	treasury.mode = ChangeValueMode::ABSOLUTE;
	treasury.player = sender;
	treasury.res = dwelling->getTotalRecruitmentCost(creature, 4);
	gameState()->apply(treasury);
	CaravanCommand command;
	command.action = caravans::Action::Recruit;
	command.player = sender;
	command.destination = expectAt<CGTownInstance>({31, 11, 0})->id;
	command.expectedNextId = gameState()->nextCaravanId;
	command.purchases = {{dwelling->id, 0, creature, 4}};
	bool accepted = false;
	EXPECT_NO_THROW(onAuthority([&] { accepted = authority->gh->handleCaravanCommand(command); }));
	ASSERT_TRUE(accepted);
	EXPECT_EQ(dwelling->creatures.front().first, 5);
	EXPECT_EQ(remembered(), 9);

	// Players take over the memory of the saved simulation when they load the game.
	const auto id = dwelling->id;
	const auto saved = gameState()->saveToMemory();
	const auto stage = settings["newHorizons"]["sightWatchStage"].Integer();
	const auto setStage = [](int64_t value)
	{
		Settings stored = settings.write["newHorizons"]["sightWatchStage"];
		stored->Integer() = value;
	};
	setStage(static_cast<int64_t>(SightWatch::Stage::CONCEAL));
	gameState()->loadFromMemory(saved);
	setStage(stage);
	const auto stock = [&](const CGObjectInstance * object) { return dynamic_cast<const CGDwelling *>(object)->creatures.front().first; };
	EXPECT_EQ(stock(gameState()->getObjInstance(id)), 5);
	EXPECT_EQ(stock(gameState()->rememberedObjects.mapOf(gameState()->players.at(rival).team).getObjInstance(id)), 9);
}
}
