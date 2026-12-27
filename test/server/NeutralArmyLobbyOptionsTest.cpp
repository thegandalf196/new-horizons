/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../server/CVCMIServer.h"
#include "../../server/LobbyNetPackVisitors.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/serializer/GameConnection.h"
#include <limits>

namespace
{
// Existing transport interface only, without opening a socket or starting an
// executor. Visitor admission tests must not send any transport bytes.
class LobbyOptionConnection final : public INetworkConnection
{
public:
	void sendPacket(const std::vector<std::byte> &) override { ADD_FAILURE() << "Unexpected transport write"; }
	void setAsyncWritesEnabled(bool) override {}
	void close() override {}
};
class NeutralArmyLobbyOptionsTest : public ::testing::Test
{
protected:
	CVCMIServer server{0, true};
	std::shared_ptr<LobbyOptionConnection> endpoint = std::make_shared<LobbyOptionConnection>();
	std::shared_ptr<GameConnection> connection = std::make_shared<GameConnection>(endpoint);
	void SetUp() override
	{
		connection->connectionID = GameConnectionID::FIRST_CONNECTION;
		server.hostClientId = connection->connectionID;
		server.si->mode = EStartMode::NEW_GAME;
	}
	bool submit(const ExtraOptionsInfo & options)
	{
		LobbySetExtraOptions pack;
		pack.extraOptionsInfo = options;
		ClientPermissionsCheckerNetPackVisitor permissions(server, connection);
		pack.visit(permissions);
		if(!permissions.getResult()) return false;
		ApplyOnServerNetPackVisitor apply(server, connection);
		pack.visit(apply);
		return apply.getResult();
	}
};
}
TEST_F(NeutralArmyLobbyOptionsTest, HostSetsAndClearsValidRequestWithoutChangingOtherFlags)
{
	for(const int32_t percent : {1, 50, 75, 100})
	{
		auto requested = server.si->extraOptionsInfo;
		requested.neutralArmySizePercent = percent;
		ASSERT_TRUE(submit(requested));
		EXPECT_EQ(server.si->extraOptionsInfo, requested);
	}
	auto absent = server.si->extraOptionsInfo;
	absent.neutralArmySizePercent.reset();
	ASSERT_TRUE(submit(absent));
	EXPECT_EQ(server.si->extraOptionsInfo, absent);
}
TEST_F(NeutralArmyLobbyOptionsTest, RecruitmentGrowthAcceptsOnlyHostChoicesInFreshScenarios)
{
	for(const int percent : {50, 75, 100})
	{
		auto requested = server.si->extraOptionsInfo;
		requested.neutralArmySizePercent = 37;
		requested.recruitmentGrowthPercent = percent;
		ASSERT_TRUE(submit(requested));
		EXPECT_EQ(server.si->extraOptionsInfo, requested);
	}
	const auto before = server.si->extraOptionsInfo;
	auto changed = before;
	changed.cheatsAllowed = !before.cheatsAllowed;
	for(const int invalid : {-1, 0, 1, 49, 51, 74, 76, 99, 101, 1000})
	{
		changed.recruitmentGrowthPercent = invalid;
		EXPECT_FALSE(submit(changed));
		EXPECT_EQ(server.si->extraOptionsInfo, before);
	}
	changed.recruitmentGrowthPercent = 50;
	for(const auto mode : {EStartMode::LOAD_GAME, EStartMode::CAMPAIGN})
	{
		server.si->mode = mode;
		EXPECT_FALSE(submit(changed));
		EXPECT_EQ(server.si->extraOptionsInfo, before);
	}
	server.si->mode = EStartMode::NEW_GAME;
	server.hostClientId = GameConnectionID(123);
	EXPECT_FALSE(submit(changed));
	EXPECT_EQ(server.si->extraOptionsInfo, before);
}

TEST_F(NeutralArmyLobbyOptionsTest, ACampaignAdmitsOnlyFogOfWar)
{
	server.si->mode = EStartMode::CAMPAIGN;
	EXPECT_FALSE(server.si->requestedFogOfWar());
	for(const bool on : {true, false})
	{
		auto requested = server.si->extraOptionsInfo;
		requested.fogOfWar = on;
		ASSERT_TRUE(submit(requested));
		EXPECT_EQ(server.si->requestedFogOfWar(), on);
	}
	const auto before = server.si->extraOptionsInfo;
	auto both = before;
	both.fogOfWar = true;
	both.caravans = false;
	EXPECT_FALSE(submit(both));
	EXPECT_EQ(server.si->extraOptionsInfo, before);

	server.si->mode = EStartMode::LOAD_GAME;
	auto loaded = before;
	loaded.fogOfWar = true;
	EXPECT_FALSE(submit(loaded));
	EXPECT_EQ(server.si->extraOptionsInfo, before);
}

TEST_F(NeutralArmyLobbyOptionsTest, NonHostCannotApplyAnOtherwiseValidRequest)
{
	server.hostClientId = GameConnectionID(123);
	const auto before = server.si->extraOptionsInfo;
	auto requested = before;
	requested.neutralArmySizePercent = 75;
	EXPECT_FALSE(submit(requested));
	EXPECT_EQ(server.si->extraOptionsInfo, before);
}
TEST_F(NeutralArmyLobbyOptionsTest, InvalidValuesRejectBeforeInstallingAnyExtraFlags)
{
	for(const int32_t percent : {std::numeric_limits<int32_t>::min(), -1, 0, 101, std::numeric_limits<int32_t>::max()})
	{
		const auto before = server.si->extraOptionsInfo;
		auto requested = before;
		requested.neutralArmySizePercent = percent;
		requested.cheatsAllowed = !before.cheatsAllowed;
		requested.recordGame = !before.recordGame;
		EXPECT_FALSE(submit(requested));
		EXPECT_EQ(server.si->extraOptionsInfo, before);
	}
}
TEST_F(NeutralArmyLobbyOptionsTest, LoadedAndCampaignChoicesAreFrozenWhileUnchangedRequestAllowsOtherFlags)
{
	server.si->extraOptionsInfo.neutralArmySizePercent = 75;
	for(const auto mode : {EStartMode::LOAD_GAME, EStartMode::CAMPAIGN})
	{
		server.si->mode = mode;
		const auto before = server.si->extraOptionsInfo;
		auto requested = before;
		requested.neutralArmySizePercent = 50;
		requested.unlimitedReplay = !before.unlimitedReplay;
		EXPECT_FALSE(submit(requested));
		EXPECT_EQ(server.si->extraOptionsInfo, before);
		requested.neutralArmySizePercent = before.neutralArmySizePercent;
		ASSERT_TRUE(submit(requested));
		EXPECT_EQ(server.si->extraOptionsInfo, requested);
	}
}
TEST_F(NeutralArmyLobbyOptionsTest, GameplayAndBattleOnlyRejectChangedNeutralRequest)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	server.setState(EServerState::GAMEPLAY);
	const auto before = server.si->extraOptionsInfo;
	auto requested = before;
	requested.neutralArmySizePercent = 75;
	EXPECT_FALSE(submit(requested));
	EXPECT_EQ(server.si->extraOptionsInfo, before);
	server.setState(EServerState::LOBBY);
	server.mi = std::make_shared<CMapInfo>();
	server.mi->mapHeader = std::make_unique<CMapHeader>();
	server.mi->mapHeader->battleOnly = true;
	EXPECT_FALSE(submit(requested));
	EXPECT_EQ(server.si->extraOptionsInfo, before);
}
