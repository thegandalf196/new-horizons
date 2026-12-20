/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/gameState/GovernorInterregnum.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorAppointments.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/EstatesPacks.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
const PlayerColor appointmentOwner(0);
const PlayerColor appointmentOpponent(1);

class GovernorAppointmentTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGTownInstance * otherTown = nullptr;
	CGHeroInstance * governor = nullptr;
	CGHeroInstance * successor = nullptr;
	Services * gameServices() override { return LIBRARY; }

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void startGame()
	{
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
		const CreatureID gremlin(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(appointmentOwner).playerActive(appointmentOpponent)
			.town({8, 10, 0}, FactionID::TOWER, appointmentOwner).townGarrison({})
			.town({8, 22, 0}, FactionID::TOWER, appointmentOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, appointmentOpponent).townGarrison({})
			.hero({25, 25, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), appointmentOwner)
				.heroGarrison({{gremlin, 1}})
			.hero({25, 28, 0}, HeroTypeID(HeroTypeID::decode("core:neela")), appointmentOwner)
				.heroGarrison({{gremlin, 1}})
			.hero({30, 28, 0}, HeroTypeID(0), appointmentOpponent).heroGarrison({{gremlin, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({8, 10, 0});
		otherTown = expectAt<CGTownInstance>({8, 22, 0});
		governor = findHeroAt({25, 25, 0});
		successor = findHeroAt({25, 28, 0});
		ASSERT_TRUE(town && otherTown && governor && successor);
		town->setVisitingHero(governor);
	}

	void startTurn(CGameHandler & handler)
	{
		handler.turnOrder->addPlayer(appointmentOwner);
		handler.turnOrder->addPlayer(appointmentOpponent);
		handler.turnOrder->onGameStarted();
		ASSERT_TRUE(handler.turnOrder->isPlayerMakingTurn(appointmentOwner));
	}
};
}

TEST_F(GovernorAppointmentTest, DismissalBlocksTownAndStableHeroForSevenElapsedDays)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), appointmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
	town->setGarrisonedHero(successor);
	EXPECT_FALSE(handler.assignTownSteward(town->id, successor->id, appointmentOwner));
	const auto deadline = gameState()->day + 7;
	ASSERT_TRUE(handler.assignTownSteward(town->id, ObjectInstanceID::NONE, appointmentOwner));
	EXPECT_EQ(newHorizonsGovernors::townAppointmentReadyDay(*town), deadline);
	EXPECT_EQ(newHorizonsGovernors::heroAppointmentReadyDay(*governor), deadline);
	town->setGarrisonedHero(nullptr);
	town->setVisitingHero(successor);
	otherTown->setVisitingHero(governor);
	EXPECT_FALSE(handler.assignTownSteward(town->id, successor->id, appointmentOwner));
	EXPECT_FALSE(handler.assignTownSteward(otherTown->id, governor->id, appointmentOwner));
	gameState()->day = deadline - 1;
	EXPECT_FALSE(handler.assignTownSteward(town->id, successor->id, appointmentOwner));
	gameState()->day = deadline;
	EXPECT_TRUE(handler.assignTownSteward(town->id, successor->id, appointmentOwner));
	EXPECT_TRUE(handler.assignTownSteward(otherTown->id, governor->id, appointmentOwner));
}

TEST_F(GovernorAppointmentTest, AbsenceAndRepeatedOwnershipKeepTheOfficeAndNoCooldown)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), appointmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
	town->setVisitingHero(nullptr);
	handler.changeObjPos(governor->id, {20, 20, 0}, appointmentOwner);
	handler.setOwner(town, appointmentOwner);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	EXPECT_TRUE(gameState()->governorInterregnum.empty());
	EXPECT_EQ(newHorizonsGovernors::heroAppointmentReadyDay(*governor), 0u);
	EXPECT_EQ(newHorizonsGovernors::townAppointmentReadyDay(*town), 0u);
}

TEST_F(GovernorAppointmentTest, CaptureEvenWhileVacantExtendsTownDeadlineAndPreservesHero)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), appointmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
	town->setVisitingHero(nullptr);
	const auto heroPosition = governor->anchorPos();
	const auto heroType = governor->getHeroTypeID();
	const auto firstDeadline = gameState()->day + 7;
	handler.setOwner(town, appointmentOpponent);
	EXPECT_EQ(newHorizonsGovernors::townAppointmentReadyDay(*town), firstDeadline);
	EXPECT_EQ(gameState()->governorInterregnum.heroReadyDays.at(heroType), firstDeadline);
	EXPECT_EQ(governor->getOwner(), appointmentOwner);
	EXPECT_EQ(governor->anchorPos(), heroPosition);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	gameState()->day += 2;
	handler.setOwner(town, appointmentOwner);
	EXPECT_EQ(newHorizonsGovernors::townAppointmentReadyDay(*town), firstDeadline + 2);
	EXPECT_EQ(newHorizonsGovernors::heroAppointmentReadyDay(*governor), firstDeadline);
	town->setVisitingHero(governor);
	EXPECT_FALSE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
}

TEST_F(GovernorAppointmentTest, HeroRemovalPreservesCooldownByStableHeroType)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), appointmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
	const auto heroType = governor->getHeroTypeID();
	const auto deadline = gameState()->day + 7;
	gameState()->getPlayerState(appointmentOwner)->removeOwnedObject(governor);
	EXPECT_EQ(gameState()->governorInterregnum.heroReadyDays.at(heroType), deadline);
	EXPECT_EQ(newHorizonsGovernors::townAppointmentReadyDay(*town), deadline);
	EXPECT_TRUE(gameState()->getPlayerState(appointmentOwner)->estates.stewards.empty());
	gameState()->getPlayerState(appointmentOwner)->addOwnedObject(governor);
	EXPECT_EQ(newHorizonsGovernors::heroAppointmentReadyDay(*governor), deadline);
	EXPECT_FALSE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
}

TEST_F(GovernorAppointmentTest, DirectAppointmentRequiresActiveOwnersTurn)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), appointmentOwner);
	CGameHandler handler(server, gameState());
	EXPECT_FALSE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
	EXPECT_TRUE(gameState()->getPlayerState(appointmentOwner)->estates.stewards.empty());
	EXPECT_TRUE(gameState()->governorInterregnum.empty());
}

TEST_F(GovernorAppointmentTest, ForgedCooldownBypassChangesNeitherTreasuryNorOffice)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), appointmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, appointmentOwner));
	ASSERT_TRUE(handler.assignTownSteward(town->id, ObjectInstanceID::NONE, appointmentOwner));
	town->setVisitingHero(successor);
	const auto * player = gameState()->getPlayerState(appointmentOwner);
	const auto resources = player->resources;
	const auto deadlines = gameState()->governorInterregnum;
	EstatesKingdomChanged bypass;
	bypass.owner = appointmentOwner;
	bypass.before = bypass.after = player->estates;
	bypass.after.stewards.emplace(town->id, successor->id);
	EXPECT_THROW(gameState()->apply(bypass), std::runtime_error);
	EXPECT_EQ(player->resources, resources);
	EXPECT_EQ(gameState()->governorInterregnum, deadlines);
	EXPECT_TRUE(player->estates.stewards.empty());
}

TEST(GovernorInterregnumState, DeadlinesRoundTripAndRefuseUnsupportedWrites)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	newHorizonsGovernors::InterregnumState state;
	state.townReadyDays.emplace(ObjectInstanceID(10), 14);
	state.heroReadyDays.emplace(HeroTypeID(4), 14);
	EXPECT_THROW(state.validateSerialization(false), std::runtime_error);
	CMemorySerializer memory;
	memory.oser & state;
	newHorizonsGovernors::InterregnumState restored;
	memory.iser & restored;
	EXPECT_EQ(restored, state);
	state.townReadyDays.begin()->second = 0;
	EXPECT_THROW(state.validate(), std::runtime_error);
}
