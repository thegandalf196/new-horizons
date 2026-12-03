/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/CaravanPacks.h"
#include "../../server/CGameHandler.h"
#include "../../server/CVCMIServer.h"
#include <boost/asio/post.hpp>

namespace
{
class CaravanPublicationTest : public TinyMapGameTest, public INetworkClientListener
{
protected:
	Services * gameServices() override { return LIBRARY; }
	std::unique_ptr<CVCMIServer> authority;
	std::unique_ptr<INetworkHandler> clientNetwork;
	NetworkConnectionPtr clientEndpoint;
	size_t deliveredFrames = 0;
	void onConnectionEstablished(const NetworkConnectionPtr & endpoint) override { clientEndpoint = endpoint; }
	void onConnectionFailed(const std::string & message) override { throw std::runtime_error(message); }
	void onDisconnected(const NetworkConnectionPtr &, const std::string &) override {}
	void onPacketReceived(const NetworkConnectionPtr &, const std::vector<std::byte> &) override
	{
		++deliveredFrames;
	}
	void drainReceiver()
	{
		clientNetwork->getContext().restart();
		clientNetwork->getContext().poll();
	}

	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0))
			.town({6, 10, 0}, FactionID::CASTLE, PlayerColor(0))
			.townGarrison({{CreatureID(2), 11}})
			.town({31, 11, 0}, FactionID::CASTLE, PlayerColor(0)).townGarrison({});
		startWithMap(std::move(builder));
		revealMap(PlayerColor(0));
		authority = std::make_unique<CVCMIServer>(0, true);
		authority->prepare(false, false);
		clientNetwork = INetworkHandler::createHandler();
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
		context.poll();
		if(failure) std::rethrow_exception(failure);
	}
	void TearDown() override
	{
		if(authority) authority->stop();
		authority.reset();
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
	EXPECT_THROW(onAuthority([&] { authority->applyPack(invalid); }), std::exception);
	drainReceiver();
	EXPECT_EQ(deliveredFrames, 0);
	EXPECT_EQ(gameState()->nextCaravanId, nextId);
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_TRUE(gameState()->replayLog.getChapters().empty());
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
	EXPECT_EQ(origin->getStackCount(SlotID(0)), 7);
	EXPECT_EQ(gameState()->caravans.size(), 1);
	ASSERT_EQ(gameState()->replayLog.getChapters().size(), 1);
	EXPECT_EQ(gameState()->replayLog.getChapters().front().packs.size(), 1);
}
}
