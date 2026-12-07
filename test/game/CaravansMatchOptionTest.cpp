/*
 * CaravansMatchOptionTest.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "CaravanTestFixture.h"
#include "../ReleasedEstatesCaptures.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameSettings.h"
#include "../../lib/StartInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace
{
using Version = ESerializationVersion;
constexpr auto PREVIOUS = Version::NEW_HORIZONS_DAYS_MARCH_OPTION;

/// Parameter: the new-game Caravans request (absent, on or off).
class CaravansMatchOptionTest : public caravanTest::CaravanTest, public ::testing::WithParamInterface<std::optional<bool>>
{
protected:
	bool expectedOn() const { return GetParam().value_or(true); }

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.caravans = GetParam();
	}

	void mapLoaded(CMap * loaded) override
	{
		caravanTest::CaravanTest::mapLoaded(loaded);
		// Only the Caravans request may stop the older writer here.
		testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded);
	}

	CaravanCommand recruit() const
	{
		CaravanCommand order;
		order.action = caravans::Action::Recruit;
		order.player = caravanTest::owner;
		order.destination = target->id;
		order.expectedNextId = gameState()->nextCaravanId;
		order.purchases = {{firstDwelling->id, 0, caravanTest::archer, 2}};
		return order;
	}
};

std::string requestName(const ::testing::TestParamInfo<std::optional<bool>> & info)
{
	return info.param ? (*info.param ? "on" : "off") : "absent";
}
}

TEST_P(CaravansMatchOptionTest, OffRefusesEveryDispatchOnTheServer)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(gameState()->getCaravanSettings().enabled, expectedOn());
	ASSERT_NE(origin->cb, nullptr);
	EXPECT_EQ(origin->cb->areCaravansEnabled(), expectedOn());
	CCallback callback(gameState(), caravanTest::owner, nullptr);
	EXPECT_EQ(callback.caravansEnabled(), expectedOn());
	EXPECT_EQ(callback.estimateCaravanTravel(origin->visitablePos(), target).has_value(), expectedOn());

	gameState()->getPlayerState(caravanTest::owner)->resources[GameResID(EGameResID::GOLD)] = 50'000;
	const auto funds = gameState()->getPlayerState(caravanTest::owner)->resources;
	EXPECT_EQ(handler->handleCaravanCommand(transfer()), expectedOn());
	EXPECT_EQ(troopCount(*origin, caravanTest::archer), expectedOn() ? 7 : 11);
	EXPECT_EQ(handler->handleCaravanCommand(recruit()), expectedOn());
	EXPECT_EQ(gameState()->caravans.size(), expectedOn() ? 2U : 0U);
	if(!expectedOn())
	{
		EXPECT_EQ(gameState()->getPlayerState(caravanTest::owner)->resources, funds);
		EXPECT_EQ(firstDwelling->creatures.front().first, 8U);
		EXPECT_EQ(gameState()->nextCaravanId, 1U);
	}
}

TEST_P(CaravansMatchOptionTest, CaptureSurvivesSaveAndReloadAndIgnoresTheLobby)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(gameState()->getStartInfo()->extraOptionsInfo.caravans, GetParam());
	EXPECT_EQ(gameState()->getInitialStartInfo()->extraOptionsInfo.caravans, GetParam());

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(loaded.getCaravanSettings().enabled, expectedOn());
	StartInfo incoming = *loaded.getStartInfo();
	incoming.mode = EStartMode::LOAD_GAME;
	incoming.extraOptionsInfo.caravans = !expectedOn();
	loaded.updateOnLoad(incoming);
	EXPECT_EQ(loaded.getCaravanSettings().enabled, expectedOn()) << "A lobby choice never changes a saved match";
	EXPECT_EQ(loaded.getStartInfo()->extraOptionsInfo.caravans, GetParam());

	CGameState reread;
	reread.preInit(LIBRARY);
	ASSERT_NO_THROW(reread.loadFromMemory(loaded.saveToMemory()));
	EXPECT_EQ(reread.getCaravanSettings().enabled, expectedOn());
	EXPECT_EQ(reread.areCaravansEnabled(), expectedOn());
}

TEST_P(CaravansMatchOptionTest, OlderWriterRefusesOffBeforePrefixAndOlderSavesLoadOn)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CMemorySerializer old;
	old.oser.version = PREVIOUS;
	if(!expectedOn())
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
	ASSERT_NO_THROW(historic.loadReplaySnapshot(ReplayPayload{old.extractBuffer(), PREVIOUS}));
	EXPECT_TRUE(historic.getCaravanSettings().enabled) << "Saves before the option keep Caravans on";
	EXPECT_FALSE(historic.getStartInfo()->extraOptionsInfo.caravans);
}

INSTANTIATE_TEST_SUITE_P(AllRequests, CaravansMatchOptionTest,
	::testing::Values(std::nullopt, true, false), requestName);

TEST(CaravansMatchOptionSerialization, RequestRoundTripsAndOlderPacketsDropIt)
{
	for(const auto request : {std::optional<bool>{}, std::optional(true), std::optional(false)})
	{
		ExtraOptionsInfo source;
		source.caravans = request;
		CMemorySerializer wire;
		source.serialize(wire.oser);
		ExtraOptionsInfo target;
		target.serialize(wire.iser);
		EXPECT_EQ(target.caravans, request);
	}
	ExtraOptionsInfo on;
	on.caravans = true;
	CMemorySerializer older;
	older.oser.version = older.iser.version = PREVIOUS;
	ASSERT_NO_THROW(on.serialize(older.oser)) << "On is the meaning of an absent older field";
	ExtraOptionsInfo target;
	target.caravans = false;
	target.serialize(older.iser);
	EXPECT_FALSE(target.caravans);
	EXPECT_TRUE(target.requestedCaravans());
}

TEST(CaravansMatchOptionSerialization, OlderWriterRefusesOffRequestBeforePrefix)
{
	StartInfo start;
	start.mode = EStartMode::NEW_GAME;
	start.extraOptionsInfo.caravans = false;
	CMemorySerializer wire;
	wire.oser.version = PREVIOUS;
	EXPECT_THROW(start.serialize(wire.oser), std::runtime_error);
	EXPECT_TRUE(wire.extractBuffer().empty());
	LobbyState lobby;
	lobby.si->extraOptionsInfo.caravans = false;
	CMemorySerializer lobbyWire;
	lobbyWire.oser.version = PREVIOUS;
	EXPECT_THROW(lobby.serialize(lobbyWire.oser), std::runtime_error);
	EXPECT_TRUE(lobbyWire.extractBuffer().empty());
	CMapInfo info;
	info.scenarioOptionsOfSave = std::make_unique<StartInfo>(start);
	CMemorySerializer infoWire;
	infoWire.oser.version = PREVIOUS;
	EXPECT_THROW(info.serialize(infoWire.oser), std::runtime_error);
	EXPECT_TRUE(infoWire.extractBuffer().empty());
}
