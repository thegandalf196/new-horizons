/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/campaign/CampaignHandler.h"
#include "../../lib/campaign/CampaignState.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/GameConnection.h"
#include "../../server/CVCMIServer.h"
#include "../../server/LobbyNetPackVisitors.h"

namespace
{
class SilentConnection final : public INetworkConnection
{
public:
	void sendPacket(const std::vector<std::byte> &) override { ADD_FAILURE() << "Unexpected transport write"; }
	void setAsyncWritesEnabled(bool) override {}
	void close() override {}
};

class DifficultyChoicesLobbyTest : public ::testing::Test
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }

protected:
	CVCMIServer server{0, true};
	std::shared_ptr<SilentConnection> endpoint = std::make_shared<SilentConnection>();
	std::shared_ptr<GameConnection> connection = std::make_shared<GameConnection>(endpoint);

	void SetUp() override
	{
		connection->connectionID = GameConnectionID::FIRST_CONNECTION;
		server.hostClientId = connection->connectionID;
		server.si->mode = EStartMode::NEW_GAME;
	}

	bool submit(CPackForLobby & pack)
	{
		ClientPermissionsCheckerNetPackVisitor permissions(server, connection);
		pack.visit(permissions);
		if(!permissions.getResult())
			return false;
		ApplyOnServerNetPackVisitor apply(server, connection);
		pack.visit(apply);
		return apply.getResult();
	}

	bool choosePiece(int piece)
	{
		LobbySetDifficulty pack;
		pack.difficulty = piece;
		return submit(pack);
	}

	bool chooseResources(EStartingResources step, EResourceOwner owner = EResourceOwner::HUMAN)
	{
		LobbySetStartingResources pack;
		pack.owner = owner;
		pack.startingResources = step;
		return submit(pack);
	}
};
}

TEST_F(DifficultyChoicesLobbyTest, EachChoiceLeavesTheOthersAlone)
{
	server.si->setDifficultyLevel(1);
	ASSERT_TRUE(choosePiece(4));
	EXPECT_EQ(server.si->getComputerPlay(), EComputerPlay::KING);
	EXPECT_EQ(server.si->startingResources, EStartingResources::AMPLE);
	ASSERT_TRUE(chooseResources(EStartingResources::MEAGRE));
	EXPECT_EQ(server.si->getComputerPlay(), EComputerPlay::KING);
	EXPECT_EQ(server.si->startingResources, EStartingResources::MEAGRE);
	EXPECT_EQ(server.si->computerStartingResources, EStartingResources::MEAGRE);
	ASSERT_TRUE(chooseResources(EStartingResources::LAVISH, EResourceOwner::COMPUTER));
	EXPECT_EQ(server.si->computerStartingResources, EStartingResources::LAVISH);
	EXPECT_EQ(server.si->startingResources, EStartingResources::MEAGRE);
	server.si->savedBeforeChoices = true;
	ASSERT_TRUE(choosePiece(200));
	EXPECT_FALSE(server.si->savedBeforeChoices) << "a new choice of the piece counts";
	EXPECT_EQ(server.si->difficulty, 4);
}

TEST_F(DifficultyChoicesLobbyTest, OnlyTheHostChooses)
{
	server.si->setDifficultyLevel(1);
	server.hostClientId = static_cast<GameConnectionID>(2);
	EXPECT_FALSE(chooseResources(EStartingResources::NONE));
	EXPECT_EQ(server.si->startingResources, EStartingResources::AMPLE);
}

TEST_F(DifficultyChoicesLobbyTest, TheCampaignScreenSetsOneLevelForAll)
{
	server.si->mode = EStartMode::CAMPAIGN;
	for(int level = 0; level < 5; ++level)
	{
		ASSERT_TRUE(choosePiece(level));
		EXPECT_EQ(server.si->getDifficultyChoices(), difficultyChoices::ofLevel(level));
	}
	EXPECT_FALSE(chooseResources(EStartingResources::LAVISH));
	EXPECT_FALSE(chooseResources(EStartingResources::NONE, EResourceOwner::COMPUTER));
	EXPECT_EQ(server.si->getDifficultyChoices(), difficultyChoices::ofLevel(4));
}

TEST_F(DifficultyChoicesLobbyTest, ACampaignScenarioBringsItsOwnLevel)
{
	server.si->mode = EStartMode::CAMPAIGN;
	server.si->campState = CampaignHandler::getCampaign("DATA/GOOD1");
	ASSERT_TRUE(server.si->campState);
	server.si->difficulty = 0;
	server.si->startingResources = EStartingResources::NONE;
	for(const auto & scenario : server.si->campState->allScenarios())
	{
		if(!server.si->campState->isAvailable(scenario))
			continue;
		server.setCampaignMap(scenario);
		const int level = server.si->campState->scenario(scenario).difficulty;
		EXPECT_EQ(server.si->getDifficultyChoices(), difficultyChoices::ofLevel(level));
	}
}

TEST(DifficultyChoicesPacket, KeepsItsStepAndOwner)
{
	LobbySetStartingResources sent;
	sent.owner = EResourceOwner::COMPUTER;
	sent.startingResources = EStartingResources::MEAGRE;
	CMemorySerializer wire;
	sent.serialize(wire.oser);
	LobbySetStartingResources received;
	received.serialize(wire.iser);
	EXPECT_EQ(received.owner, EResourceOwner::COMPUTER);
	EXPECT_EQ(received.startingResources, EStartingResources::MEAGRE);
}
