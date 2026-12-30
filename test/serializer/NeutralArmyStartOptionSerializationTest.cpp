/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/StartInfo.h"
#include "../../lib/GameSettings.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <array>
#include <limits>

namespace neutralArmyStartOptionSerializationTest
{

namespace
{
using Version = ESerializationVersion;
template<class T> std::vector<std::byte> encode(T & value, Version epoch = Version::CURRENT)
{
	CMemorySerializer wire;
	wire.oser.version = epoch;
	value.serialize(wire.oser);
	return wire.extractBuffer();
}
template<class T> void currentRoundtrip(T & source, T & target)
{
	CMemorySerializer wire(encode(source));
	ASSERT_NO_THROW(target.serialize(wire.iser));
}
std::vector<std::byte> directExtraWire(const ExtraOptionsInfo & flags, std::optional<int32_t> value, bool withOption)
{
	// Narrow malformed-wire fixture. A valid four-field control below must
	// match the ordinary codec before using an invalid trailing integer.
	CMemorySerializer wire;
	wire.oser & flags.cheatsAllowed;
	wire.oser & flags.unlimitedReplay;
	wire.oser & flags.recordGame;
	if(withOption)
	{
		wire.oser & value;
		std::optional<int32_t> absentLeadershipMode; // Current-format trailing request (1189).
		wire.oser & absentLeadershipMode;
		std::optional<bool> absentGovernors; // Current-format trailing request (1190).
		wire.oser & absentGovernors;
		std::optional<bool> absentDaysMarch; // Current-format trailing request (1191).
		wire.oser & absentDaysMarch;
		std::optional<bool> absentCaravans; // Current-format trailing request (1192).
		wire.oser & absentCaravans;
		std::optional<bool> absentFogOfWar; // Current-format trailing request (Fog of War).
		wire.oser & absentFogOfWar;
		std::optional<tournament::Request> absentTournament; // Current-format trailing request (1221).
		wire.oser & absentTournament;
	}
	return wire.extractBuffer();
}
class NeutralArmyStartOptionSerializationTest : public ::testing::TestWithParam<int> {};
}
TEST_P(NeutralArmyStartOptionSerializationTest, EveryExplicitValueSurvivesEveryOwner)
{
	StartInfo start;
	start.mode = EStartMode::NEW_GAME;
	start.extraOptionsInfo.neutralArmySizePercent = GetParam();
	ExtraOptionsInfo extraDecoded;
	ASSERT_NO_FATAL_FAILURE(currentRoundtrip(start.extraOptionsInfo, extraDecoded));
	EXPECT_EQ(extraDecoded, start.extraOptionsInfo);
	StartInfo startDecoded;
	ASSERT_NO_FATAL_FAILURE(currentRoundtrip(start, startDecoded));
	EXPECT_EQ(startDecoded.extraOptionsInfo, start.extraOptionsInfo);
	LobbySetExtraOptions set;
	set.extraOptionsInfo = start.extraOptionsInfo;
	LobbySetExtraOptions setDecoded;
	ASSERT_NO_FATAL_FAILURE(currentRoundtrip(set, setDecoded));
	EXPECT_EQ(setDecoded.extraOptionsInfo, start.extraOptionsInfo);
	CMapInfo savedMap;
	savedMap.scenarioOptionsOfSave = std::make_unique<StartInfo>(start);
	CMapInfo mapDecoded;
	ASSERT_NO_FATAL_FAILURE(currentRoundtrip(savedMap, mapDecoded));
	ASSERT_NE(mapDecoded.scenarioOptionsOfSave, nullptr);
	EXPECT_EQ(mapDecoded.scenarioOptionsOfSave->extraOptionsInfo, start.extraOptionsInfo);
	LobbyState state;
	state.si = std::make_shared<StartInfo>(start);
	LobbyState stateDecoded;
	ASSERT_NO_FATAL_FAILURE(currentRoundtrip(state, stateDecoded));
	EXPECT_EQ(stateDecoded.si->extraOptionsInfo, start.extraOptionsInfo);
	// Isolate the second owned StartInfo route, inside saved-map metadata.
	state.si->extraOptionsInfo.neutralArmySizePercent.reset();
	state.mi = std::make_shared<CMapInfo>();
	state.mi->scenarioOptionsOfSave = std::make_unique<StartInfo>(start);
	LobbyUpdateState update;
	update.state = state;
	LobbyUpdateState updateDecoded;
	ASSERT_NO_FATAL_FAILURE(currentRoundtrip(update, updateDecoded));
	ASSERT_NE(updateDecoded.state.mi, nullptr);
	ASSERT_NE(updateDecoded.state.mi->scenarioOptionsOfSave, nullptr);
	EXPECT_EQ(updateDecoded.state.mi->scenarioOptionsOfSave->extraOptionsInfo, start.extraOptionsInfo);
	LobbyStartGame begin;
	begin.initializedStartInfo = std::make_shared<StartInfo>(start);
	LobbyStartGame beginDecoded;
	ASSERT_NO_FATAL_FAILURE(currentRoundtrip(begin, beginDecoded));
	ASSERT_NE(beginDecoded.initializedStartInfo, nullptr);
	EXPECT_EQ(beginDecoded.initializedStartInfo->extraOptionsInfo, start.extraOptionsInfo);
}
INSTANTIATE_TEST_SUITE_P(SelectedPercentages, NeutralArmyStartOptionSerializationTest, ::testing::Values(1, 50, 75, 100));
TEST(NeutralArmyStartOptionSerialization, InvalidEncodeRejectsBeforeFlagsAndInvalidReadRejects)
{
	for(const int32_t value : {std::numeric_limits<int32_t>::min(), -1, 0, 101, std::numeric_limits<int32_t>::max()})
	{
		ExtraOptionsInfo bad;
		bad.neutralArmySizePercent = value;
		CMemorySerializer wire;
		EXPECT_THROW(bad.serialize(wire.oser), std::runtime_error);
		EXPECT_TRUE(wire.extractBuffer().empty());
		ExtraOptionsInfo valid;
		valid.neutralArmySizePercent = 75;
		ASSERT_EQ(encode(valid), directExtraWire(valid, 75, true));
		CMemorySerializer malformed(directExtraWire(valid, value, true));
		ExtraOptionsInfo discarded;
		EXPECT_THROW(discarded.serialize(malformed.iser), std::runtime_error);
	}
}

TEST(RecruitmentGrowthStartOption, LiveLobbyCarriesTheRequestWithoutAddingSavedFields)
{
	LobbyState lobby;
	lobby.si->mode = EStartMode::NEW_GAME;
	lobby.si->extraOptionsInfo.neutralArmySizePercent = 37;
	const auto savedFlags = encode(lobby.si->extraOptionsInfo);
	const auto savedStart = encode(*lobby.si);
	const auto savedLobby = encode(lobby);
	LobbyStartGame begin;
	begin.initializedStartInfo = lobby.si;
	const auto savedBegin = encode(begin);

	for(const int percent : {50, 75, 100})
	{
		LobbySetExtraOptions request;
		request.extraOptionsInfo = lobby.si->extraOptionsInfo;
		request.extraOptionsInfo.recruitmentGrowthPercent = percent;
		LobbySetExtraOptions received;
		ASSERT_NO_FATAL_FAILURE(currentRoundtrip(request, received));
		ASSERT_EQ(received.extraOptionsInfo, request.extraOptionsInfo);
		lobby.si->extraOptionsInfo = received.extraOptionsInfo;

		LobbyUpdateState update;
		update.state = lobby;
		update.refreshList = true;
		LobbyUpdateState reply;
		ASSERT_NO_FATAL_FAILURE(currentRoundtrip(update, reply));
		ASSERT_TRUE(reply.state.si);
		EXPECT_TRUE(reply.refreshList);
		EXPECT_EQ(reply.state.si->extraOptionsInfo, request.extraOptionsInfo);
		const auto fresh = reply.state.si->copyForInitialization();
		ASSERT_TRUE(fresh);
		EXPECT_EQ(fresh->extraOptionsInfo, request.extraOptionsInfo);

		EXPECT_EQ(encode(lobby.si->extraOptionsInfo), savedFlags);
		EXPECT_EQ(encode(*lobby.si), savedStart);
		EXPECT_EQ(encode(lobby), savedLobby);
		EXPECT_EQ(encode(begin), savedBegin);
		StartInfo reused;
		reused.extraOptionsInfo = request.extraOptionsInfo;
		ASSERT_NO_FATAL_FAILURE(currentRoundtrip(*lobby.si, reused));
		EXPECT_FALSE(reused.extraOptionsInfo.recruitmentGrowthPercent);
		EXPECT_EQ(reused.extraOptionsInfo.neutralArmySizePercent, 37);
	}
}

TEST(RecruitmentGrowthStartOption, InvalidLobbyChoicesFailBeforeWriteAndOnRead)
{
	LobbySetExtraOptions request;
	request.extraOptionsInfo.recruitmentGrowthPercent = 74;
	CMemorySerializer outgoing;
	EXPECT_THROW(request.serialize(outgoing.oser), std::runtime_error);
	EXPECT_TRUE(outgoing.extractBuffer().empty());

	CMemorySerializer incoming;
	incoming.oser & request.extraOptionsInfo;
	incoming.oser & request.extraOptionsInfo.recruitmentGrowthPercent;
	LobbySetExtraOptions target;
	EXPECT_THROW(target.serialize(incoming.iser), std::runtime_error);
}
}
