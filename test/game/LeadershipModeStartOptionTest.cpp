/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../ReleasedEstatesCaptures.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/callback/CGameInfoCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/serializer/CMemorySerializer.h"


namespace
{
using Version = ESerializationVersion;
constexpr auto PREVIOUS = Version::NEW_HORIZONS_LEADERSHIP_BYPASS;

class LeadershipModeStartOptionTest : public TinyMapGameTest,
	public ::testing::WithParamInterface<std::optional<LeadershipMode>>
{
protected:
	Services * gameServices() override { return LIBRARY; }
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		// Older writers in these tests need captures from before format 1192.
		testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded);
	}
	void configureWorldInitialization(StartInfo & info, GameRandomizer & rng) const override
	{
		info.extraOptionsInfo.leadershipMode = GetParam();
		rng.setSeed(1337);
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0)).heroGarrison({{CreatureID(0), 7}})
			.hero({8, 8, 0}, HeroTypeID(1), PlayerColor(1)).heroGarrison({{CreatureID(0), 7}});
		startWithMap(std::move(builder));
	}
	LeadershipMode expected() const { return GetParam().value_or(LeadershipMode::SOFT); }
};

std::string requestName(const ::testing::TestParamInfo<std::optional<LeadershipMode>> & info)
{
	return info.param ? leadershipModes::key(*info.param) : "absent";
}
}

TEST_P(LeadershipModeStartOptionTest, FreshCaptureReachesHeroesAndSurvivesSaveAndReload)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(gameState()->leadershipMode, expected());
	EXPECT_EQ(gameState()->getStartInfo()->extraOptionsInfo.leadershipMode, GetParam());
	EXPECT_EQ(gameState()->getInitialStartInfo()->extraOptionsInfo.leadershipMode, GetParam());
	const auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(hero->cb, nullptr);
	EXPECT_EQ(hero->cb->getLeadershipMode(), expected());

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(loaded.leadershipMode, expected());
	StartInfo incoming = *loaded.getStartInfo();
	incoming.mode = EStartMode::LOAD_GAME;
	incoming.extraOptionsInfo.leadershipMode = expected() == LeadershipMode::NO ? LeadershipMode::HARD : LeadershipMode::NO;
	loaded.updateOnLoad(incoming);
	EXPECT_EQ(loaded.leadershipMode, expected()) << "A lobby choice never changes a saved match";
	EXPECT_EQ(loaded.getStartInfo()->extraOptionsInfo.leadershipMode, GetParam());

	CGameState reread;
	reread.preInit(LIBRARY);
	ASSERT_NO_THROW(reread.loadFromMemory(loaded.saveToMemory()));
	EXPECT_EQ(reread.leadershipMode, expected());
}

TEST_P(LeadershipModeStartOptionTest, OlderWriterRefusesNonSoftBeforePrefixAndOlderReaderLoadsSoft)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gameState()->leadershipBypass = true;
	CMemorySerializer old;
	old.oser.version = PREVIOUS;
	if(expected() != LeadershipMode::SOFT)
	{
		EXPECT_THROW(gameState()->serialize(old.oser), std::runtime_error);
		EXPECT_TRUE(old.extractBuffer().empty());
		LobbyStartGame begin;
		begin.initializedStartInfo = std::make_shared<StartInfo>(*gameState()->getStartInfo());
		begin.initializedGameState = gameState();
		CMemorySerializer lobbyWire;
		lobbyWire.oser.version = PREVIOUS;
		EXPECT_THROW(begin.serialize(lobbyWire.oser), std::runtime_error);
		EXPECT_TRUE(lobbyWire.extractBuffer().empty());
		return;
	}
	ASSERT_NO_THROW(gameState()->serialize(old.oser));
	CGameState historic;
	historic.preInit(LIBRARY);
	historic.leadershipMode = LeadershipMode::HARD;
	ASSERT_NO_THROW(historic.loadReplaySnapshot(ReplayPayload{old.extractBuffer(), PREVIOUS}));
	EXPECT_EQ(historic.leadershipMode, LeadershipMode::SOFT);
	EXPECT_TRUE(historic.leadershipBypass) << "A Beta 17/18 cheat-on save keeps its separate override";
	EXPECT_FALSE(historic.getStartInfo()->extraOptionsInfo.leadershipMode);
}

INSTANTIATE_TEST_SUITE_P(AllRequests, LeadershipModeStartOptionTest,
	::testing::Values(std::nullopt, LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD), requestName);

TEST(LeadershipModePolicy, WireValuesAreStableAndUnknownValuesAreRejected)
{
	EXPECT_EQ(leadershipModes::toWire(LeadershipMode::NO), 0);
	EXPECT_EQ(leadershipModes::toWire(LeadershipMode::SOFT), 1);
	EXPECT_EQ(leadershipModes::toWire(LeadershipMode::HARD), 2);
	for(const auto mode : {LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD})
		EXPECT_EQ(leadershipModes::fromWire(leadershipModes::toWire(mode)), mode);
	for(const int32_t value : {-1, 3, 7, 127, 255})
		EXPECT_THROW(leadershipModes::fromWire(value), std::runtime_error);
	EXPECT_EQ(leadershipModes::DEFAULT, LeadershipMode::SOFT);
	EXPECT_EQ(leadershipModes::nameTextId(LeadershipMode::HARD), "vcmi.optionsTab.leadershipMode.hard");
}

TEST(LeadershipModePolicy, NamedOutcomesSeparateEfficiencyContentAndAdmission)
{
	using namespace leadershipModes;
	EXPECT_FALSE(appliesEfficiencyPenalty(LeadershipMode::NO));
	EXPECT_TRUE(appliesEfficiencyPenalty(LeadershipMode::SOFT));
	EXPECT_FALSE(appliesEfficiencyPenalty(LeadershipMode::HARD));
	EXPECT_FALSE(hasLeadership(LeadershipMode::NO));
	EXPECT_TRUE(hasLeadership(LeadershipMode::SOFT));
	EXPECT_TRUE(hasLeadership(LeadershipMode::HARD));
	EXPECT_FALSE(offersAuthority(LeadershipMode::NO));
	EXPECT_FALSE(capsStackAdmission(LeadershipMode::SOFT));
	EXPECT_TRUE(capsStackAdmission(LeadershipMode::HARD));
	EXPECT_FALSE(developsWithAdministrativeLeadership(LeadershipMode::NO));
}

TEST(LeadershipModeSerialization, RequestRoundTripsAndOlderPacketsDropIt)
{
	for(const auto request : {std::optional<LeadershipMode>{}, std::optional(LeadershipMode::NO),
		std::optional(LeadershipMode::SOFT), std::optional(LeadershipMode::HARD)})
	{
		ExtraOptionsInfo source;
		source.leadershipMode = request;
		CMemorySerializer wire;
		source.serialize(wire.oser);
		ExtraOptionsInfo target;
		target.serialize(wire.iser);
		EXPECT_EQ(target.leadershipMode, request);
	}
	ExtraOptionsInfo soft;
	soft.leadershipMode = LeadershipMode::SOFT;
	CMemorySerializer older;
	older.oser.version = older.iser.version = PREVIOUS;
	ASSERT_NO_THROW(soft.serialize(older.oser)) << "Soft is the meaning of an absent older field";
	ExtraOptionsInfo target;
	target.leadershipMode = LeadershipMode::HARD;
	target.serialize(older.iser);
	EXPECT_FALSE(target.leadershipMode);
}

TEST(LeadershipModeSerialization, OlderWriterRefusesNonDefaultRequestBeforePrefix)
{
	for(const auto mode : {LeadershipMode::NO, LeadershipMode::HARD})
	{
		StartInfo start;
		start.mode = EStartMode::NEW_GAME;
		start.extraOptionsInfo.leadershipMode = mode;
		CMemorySerializer wire;
		wire.oser.version = PREVIOUS;
		EXPECT_THROW(start.serialize(wire.oser), std::runtime_error);
		EXPECT_TRUE(wire.extractBuffer().empty());
		LobbyState lobby;
		lobby.si->extraOptionsInfo.leadershipMode = mode;
		CMemorySerializer lobbyWire;
		lobbyWire.oser.version = PREVIOUS;
		EXPECT_THROW(lobby.serialize(lobbyWire.oser), std::runtime_error);
		EXPECT_TRUE(lobbyWire.extractBuffer().empty());
	}
}

TEST(LeadershipModeSerialization, OutOfRangeRequestIsRejected)
{
	// Hand-written current-format ExtraOptionsInfo with an unknown mode value.
	CMemorySerializer wire;
	bool cheats = true, replay = false, record = false;
	std::optional<int32_t> neutral;
	std::optional<int32_t> mode = 7;
	wire.oser & cheats;
	wire.oser & replay;
	wire.oser & record;
	wire.oser & neutral;
	wire.oser & mode;
	ExtraOptionsInfo target;
	EXPECT_THROW(target.serialize(wire.iser), std::runtime_error);
}
