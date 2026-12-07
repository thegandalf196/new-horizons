/*
 * DaysMarchOptionTest.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "ArmyAdmissionTestFixture.h"
#include "../ReleasedEstatesCaptures.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"

#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/TavernSlot.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/pathfinder/NewHorizonsMarchLeft.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../mock/TinyH3MBuilder.h"

namespace dm = newHorizonsMarchLeft;

namespace
{
using Version = ESerializationVersion;
constexpr auto PREVIOUS = Version::NEW_HORIZONS_GOVERNORS_OPTION;

/// Parameter: the new-game Day's March request (absent, on or off).
class DaysMarchOptionTest : public TinyMapGameTest, public ::testing::WithParamInterface<std::optional<bool>>
{
protected:
	const PlayerColor player = PlayerColor(0);
	const CreatureID pikeman = CreatureID(CreatureID::decode("core:pikeman"));
	const CreatureID archer = CreatureID(CreatureID::decode("core:archer"));
	CGHeroInstance * giver = nullptr;
	CGHeroInstance * receiver = nullptr;
	std::unique_ptr<armyAdmissionTest::LeadershipRecordingServer> server;
	std::unique_ptr<CGameHandler> handler;
	int requests = 0;

	bool expectedOn() const { return GetParam().value_or(true); }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.daysMarch = GetParam();
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		// Older writers in these tests need captures from before format 1192.
		testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
	}

	void start()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(player).playerActive(PlayerColor(1))
			.town({30, 30, 0}, FactionID::CASTLE, PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), player)
			.hero({9, 5, 0}, HeroTypeID(HeroTypeID::decode("core:valeska")), player);
		startWithMap(std::move(builder));
		giver = findHeroAt({5, 5, 0});
		receiver = findHeroAt({9, 5, 0});
		ASSERT_NE(giver, nullptr);
		ASSERT_NE(receiver, nullptr);
		ASSERT_TRUE(giver->usesNewHorizonsMovement());
		giver->clearSlots();
		receiver->clearSlots();
		ASSERT_TRUE(giver->setCreature(SlotID(0), pikeman, 20));
		ASSERT_TRUE(giver->setCreature(SlotID(1), archer, 5));
		ASSERT_TRUE(receiver->setCreature(SlotID(0), pikeman, 3));
		for(auto * hero : {giver, receiver})
		{
			SetMovePoints refresh(hero->id, dm::fullDailyMovement(*hero));
			gameState()->apply(refresh);
		}
		server = std::make_unique<armyAdmissionTest::LeadershipRecordingServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		gameState()->actingPlayers.insert(player);
	}

	int day() const { return gameState()->getCalendar().getCurrentDay(); }

	void march(CGHeroInstance & hero, int remaining)
	{
		SetMovePoints spend(hero.id, remaining);
		handler->sendAndApply(spend);
	}

	void arrange(ui8 what, SlotID first, SlotID second, ObjectInstanceID firstArmy, ObjectInstanceID secondArmy, int value = 0)
	{
		ArrangeStacks request(what, first, second, firstArmy, secondArmy, value);
		request.player = player;
		request.requestID = ++requests;
		handler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);
		ASSERT_FALSE(server->responses.empty());
		ASSERT_TRUE(server->responses.back().result);
	}
};

std::string requestName(const ::testing::TestParamInfo<std::optional<bool>> & info)
{
	return info.param ? (*info.param ? "on" : "off") : "absent";
}
}

TEST_P(DaysMarchOptionTest, TheCapturedOptionGatesEveryMarchEffect)
{
	ASSERT_NO_FATAL_FAILURE(start());
	EXPECT_EQ(gameState()->daysMarchEnabled, expectedOn());
	ASSERT_NE(giver->cb, nullptr);
	EXPECT_EQ(giver->cb->isDaysMarchEnabled(), expectedOn());
	EXPECT_EQ(dm::appliesTo(*giver), expectedOn());

	// Spending movement records march left only while the rule is on.
	handler->heroExchange(giver->id, receiver->id);
	const int giverFull = dm::fullDailyMovement(*giver);
	march(*giver, giverFull / 4);
	const int recorded = giver->getStack(SlotID(1)).getMarchLeft(day());
	EXPECT_EQ(recorded < dm::FULL, expectedOn());
	EXPECT_EQ(dm::hasMarchedToday(*giver, day()), expectedOn());

	// The exchange warning and the AI's stranding guard both use this projection.
	const auto effects = dm::projectTransfers({{giver, SlotID(1), receiver, SlotID(1), false}}, day());
	EXPECT_EQ(effects.empty(), !expectedOn());

	// Hover text gains the suffix only for a stack that recorded a march.
	const std::string hover = "Select Archers";
	EXPECT_EQ(dm::withMarchLeft(hover, &giver->getStack(SlotID(1)), day()) == hover, !expectedOn());

	// Receiving the marched troops limits the receiver only while the rule is on.
	const int receiverFull = dm::fullDailyMovement(*receiver);
	ASSERT_EQ(receiver->movementPointsRemaining(), receiverFull);
	ASSERT_NO_FATAL_FAILURE(arrange(1, SlotID(1), SlotID(1), giver->id, receiver->id));
	const int expectedMovement = expectedOn() ? dm::movementAfterReceiving(receiverFull, receiverFull, recorded) : receiverFull;
	EXPECT_EQ(receiver->movementPointsRemaining(), expectedMovement);

	// A merge keeps the lower march left; off, there is nothing to carry.
	ASSERT_NO_FATAL_FAILURE(arrange(3, SlotID(0), SlotID(0), giver->id, receiver->id, 8));
	EXPECT_EQ(receiver->getStack(SlotID(0)).getMarchLeft(day()) < dm::FULL, expectedOn());
	EXPECT_EQ(dm::hasMarchedToday(*receiver, day()), expectedOn());
}

TEST_P(DaysMarchOptionTest, ADismissedHeroHiredAgainTheSameDayKeepsMovementOnlyUnderTheRule)
{
	ASSERT_NO_FATAL_FAILURE(start());
	const int full = dm::fullDailyMovement(*giver);
	march(*giver, full / 4);
	const auto heroType = giver->getHeroTypeID();
	ASSERT_TRUE(handler->removeObject(giver, player));
	auto * pooled = gameState()->getMap().tryGetFromHeroPool(heroType);
	ASSERT_NE(pooled, nullptr);

	SetAvailableHero offer;
	offer.player = player;
	offer.slotID = TavernHeroSlot::NATIVE;
	offer.roleID = TavernSlotRole::SINGLE_UNIT;
	offer.hid = heroType;
	offer.army.setCreature(SlotID(0), pikeman, 1);
	offer.replenishPoints = true;
	gameState()->apply(offer);
	EXPECT_EQ(pooled->movementPointsRemaining(), expectedOn() ? full / 4 : dm::fullDailyMovement(*pooled));
}

TEST_P(DaysMarchOptionTest, FreshCaptureSurvivesSaveAndReloadAndIgnoresTheLobby)
{
	ASSERT_NO_FATAL_FAILURE(start());
	EXPECT_EQ(gameState()->getStartInfo()->extraOptionsInfo.daysMarch, GetParam());
	EXPECT_EQ(gameState()->getInitialStartInfo()->extraOptionsInfo.daysMarch, GetParam());

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(loaded.daysMarchEnabled, expectedOn());
	StartInfo incoming = *loaded.getStartInfo();
	incoming.mode = EStartMode::LOAD_GAME;
	incoming.extraOptionsInfo.daysMarch = !expectedOn();
	loaded.updateOnLoad(incoming);
	EXPECT_EQ(loaded.daysMarchEnabled, expectedOn()) << "A lobby choice never changes a saved match";
	EXPECT_EQ(loaded.getStartInfo()->extraOptionsInfo.daysMarch, GetParam());

	CGameState reread;
	reread.preInit(LIBRARY);
	ASSERT_NO_THROW(reread.loadFromMemory(loaded.saveToMemory()));
	EXPECT_EQ(reread.daysMarchEnabled, expectedOn());
}

TEST_P(DaysMarchOptionTest, OlderWriterRefusesOffBeforePrefixAndOlderReaderLoadsOn)
{
	ASSERT_NO_FATAL_FAILURE(start());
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
	historic.daysMarchEnabled = false;
	ASSERT_NO_THROW(historic.loadReplaySnapshot(ReplayPayload{old.extractBuffer(), PREVIOUS}));
	EXPECT_TRUE(historic.daysMarchEnabled) << "Saves before the option keep today's Day's March";
	EXPECT_FALSE(historic.getStartInfo()->extraOptionsInfo.daysMarch);
}

INSTANTIATE_TEST_SUITE_P(AllRequests, DaysMarchOptionTest,
	::testing::Values(std::nullopt, true, false), requestName);

TEST(DaysMarchOptionSerialization, RequestRoundTripsAndOlderPacketsDropIt)
{
	for(const auto request : {std::optional<bool>{}, std::optional(true), std::optional(false)})
	{
		ExtraOptionsInfo source;
		source.daysMarch = request;
		CMemorySerializer wire;
		source.serialize(wire.oser);
		ExtraOptionsInfo target;
		target.serialize(wire.iser);
		EXPECT_EQ(target.daysMarch, request);
	}
	ExtraOptionsInfo on;
	on.daysMarch = true;
	CMemorySerializer older;
	older.oser.version = older.iser.version = PREVIOUS;
	ASSERT_NO_THROW(on.serialize(older.oser)) << "On is the meaning of an absent older field";
	ExtraOptionsInfo target;
	target.daysMarch = false;
	target.serialize(older.iser);
	EXPECT_FALSE(target.daysMarch);
	EXPECT_TRUE(target.requestedDaysMarch());
}

TEST(DaysMarchOptionSerialization, OlderWriterRefusesOffRequestBeforePrefix)
{
	StartInfo start;
	start.mode = EStartMode::NEW_GAME;
	start.extraOptionsInfo.daysMarch = false;
	CMemorySerializer wire;
	wire.oser.version = PREVIOUS;
	EXPECT_THROW(start.serialize(wire.oser), std::runtime_error);
	EXPECT_TRUE(wire.extractBuffer().empty());
	LobbyState lobby;
	lobby.si->extraOptionsInfo.daysMarch = false;
	CMemorySerializer lobbyWire;
	lobbyWire.oser.version = PREVIOUS;
	EXPECT_THROW(lobby.serialize(lobbyWire.oser), std::runtime_error);
	EXPECT_TRUE(lobbyWire.extractBuffer().empty());
}

TEST(DaysMarchOptionSerialization, InvalidBooleanRequestIsRejected)
{
	// Hand-written current-format ExtraOptionsInfo with a corrupt boolean in the request.
	CMemorySerializer wire;
	bool cheats = true, replay = false, record = false;
	std::optional<int32_t> neutral;
	std::optional<int32_t> leadership;
	std::optional<int32_t> governors;
	bool present = true;
	uint8_t corrupt = 7;
	wire.oser & cheats;
	wire.oser & replay;
	wire.oser & record;
	wire.oser & neutral;
	wire.oser & leadership;
	wire.oser & governors;
	wire.oser & present;
	wire.oser & corrupt;
	ExtraOptionsInfo target;
	EXPECT_THROW(target.serialize(wire.iser), std::runtime_error);
}
