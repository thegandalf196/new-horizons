/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../ElementalAttunementHistoricalRules.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/CRandomGenerator.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorHallEconomy.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorsMatchOption.h"
#include "../../lib/mapObjects/TownSpecialization.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/mapping/GovernorRules.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/GovernorProjectService.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
using Version = ESerializationVersion;
constexpr auto PREVIOUS = Version::NEW_HORIZONS_LEADERSHIP_MODES;
const PlayerColor matchOwner(0);
const PlayerColor matchOpponent(1);

class GovernorsMatchFixture : public TinyMapGameTest
{
protected:
	std::optional<bool> request;
	bool preExpansionRules = false; ///< Captures the installed Governor rules without the 1193 project expansion.
	/// Released captures (Estates policy 2, Lord of the Crypts) predate format 1197.
	bool releasedCaptures = false;
	/// False models a map that disabled Governors before the Off request existed.
	bool installedGovernors = true;
	CGTownInstance * town = nullptr;
	CGTownInstance * neutralTown = nullptr;
	CGHeroInstance * hero = nullptr;

	Services * gameServices() override { return LIBRARY; }
	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.governors = request;
	}
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		// The installed rule: the shipped configuration enables Governors.
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(installedGovernors));
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
		if(releasedCaptures)
		{
			heroes = elementalAttunementHistoricalHeroes(std::move(heroes));
			heroes["revisedSpecialties"].Struct().erase("graveProfiteer");
			heroes["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
			heroes.setOverrideFlag(true);
			perks = elementalAttunementHistoricalRules();
			perks["estatesPolicyVersion"].Integer() = 2;
			perks.setOverrideFlag(true);
			auto releasedSpecs = JsonNode(JsonPath::builtin("config/gameConfig"))["settings"]["towns"]["specializations"];
			releasedSpecs.setOverrideFlag(true);
			loaded->overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, std::move(releasedSpecs));
		}
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
		if(preExpansionRules)
		{
			auto rules = JsonNode(JsonPath::builtin("config/gameConfig"))["settings"]["towns"]["governorRules"];
			std::erase_if(rules.Struct(), [](const auto & rule) { return governors::projectExpansionRule(rule.first); });
			loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
		}
	}
	void startGame()
	{
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
		const CreatureID gremlin(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(matchOwner).playerActive(matchOpponent)
			.town({8, 10, 0}, FactionID::TOWER, matchOwner).townGarrison({})
			.town({20, 8, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, matchOpponent).townGarrison({})
			.hero({25, 25, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), matchOwner)
				.heroGarrison({{gremlin, 1}})
			.hero({30, 28, 0}, HeroTypeID(0), matchOpponent).heroGarrison({{gremlin, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({8, 10, 0});
		neutralTown = expectAt<CGTownInstance>({20, 8, 0});
		hero = findHeroAt({25, 25, 0});
		ASSERT_TRUE(town && neutralTown && hero);
	}
	void startTurn(CGameHandler & handler)
	{
		handler.turnOrder->addPlayer(matchOwner);
		handler.turnOrder->addPlayer(matchOpponent);
		handler.turnOrder->onGameStarted();
		ASSERT_TRUE(handler.turnOrder->isPlayerMakingTurn(matchOwner));
	}
	bool expected() const { return request.value_or(true); }
};

class GovernorsStartOptionTest : public GovernorsMatchFixture,
	public ::testing::WithParamInterface<std::optional<bool>>
{
protected:
	GovernorsStartOptionTest() { request = GetParam(); }
};

std::string requestName(const ::testing::TestParamInfo<std::optional<bool>> & info)
{
	return info.param ? (*info.param ? "on" : "off") : "absent";
}
}

TEST_P(GovernorsStartOptionTest, FreshCaptureMatchesRequestAndSurvivesSaveAndReload)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	EXPECT_EQ(gameState()->areGovernorsEnabled(), expected());
	EXPECT_FALSE(gameState()->getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC));
	EXPECT_EQ(map()->governorJurisdictionTown(town->visitablePos()), expected() ? town->id : ObjectInstanceID::NONE);
	if(!expected())
		EXPECT_TRUE(gameState()->getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES).Struct().empty());
	EXPECT_EQ(gameState()->getStartInfo()->extraOptionsInfo.governors, request);
	EXPECT_EQ(town->cb->areGovernorsEnabled(), expected());

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(loaded.areGovernorsEnabled(), expected());
	StartInfo incoming = *loaded.getStartInfo();
	incoming.mode = EStartMode::LOAD_GAME;
	incoming.extraOptionsInfo.governors = !expected();
	loaded.updateOnLoad(incoming);
	EXPECT_EQ(loaded.areGovernorsEnabled(), expected()) << "A lobby choice never changes a saved match";
	EXPECT_EQ(loaded.getStartInfo()->extraOptionsInfo.governors, request);

	CGameState reread;
	reread.preInit(LIBRARY);
	ASSERT_NO_THROW(reread.loadFromMemory(loaded.saveToMemory()));
	EXPECT_EQ(reread.areGovernorsEnabled(), expected());
}

TEST_P(GovernorsStartOptionTest, OlderWriterRefusesOffBeforePrefixAndOlderReaderKeepsTheCapturedRule)
{
	// The older writer predates the project expansion, so the world must not capture it.
	preExpansionRules = true;
	releasedCaptures = true; // Only the Governors request may stop the older writer here.
	ASSERT_NO_FATAL_FAILURE(startGame());
	CMemorySerializer old;
	old.oser.version = PREVIOUS;
	if(!expected())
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
	EXPECT_TRUE(historic.areGovernorsEnabled()) << "Older saves keep their captured Governors setting";
	EXPECT_FALSE(historic.getStartInfo()->extraOptionsInfo.governors);
}

INSTANTIATE_TEST_SUITE_P(AllRequests, GovernorsStartOptionTest,
	::testing::Values(std::nullopt, std::optional(true), std::optional(false)), requestName);

TEST_F(GovernorsMatchFixture, OffTownsUseVanillaHallsNoStewardsAndNoGovernorService)
{
	request = false;
	ASSERT_NO_FATAL_FAILURE(startGame());
	EXPECT_FALSE(newHorizonsGovernors::GOVERNORS_OFF_KEEPS_REDUCED_HALLS);
	EXPECT_EQ(newHorizonsGovernors::buildingIncome(*town, BuildingID::TOWN_HALL)[EGameResID::GOLD], 1000);
	EXPECT_EQ(newHorizonsGovernors::buildingIncome(*town, BuildingID::CAPITOL)[EGameResID::GOLD], 4000);
	EXPECT_EQ(town->getBuildingCost(BuildingID::CITY_HALL)[EGameResID::GOLD], 5000);

	town->addBuilding(BuildingID::DWELL_LVL_1);
	EXPECT_GT(town->creatureGrowth(0), 0);
	for(const auto & entry : town->getGrowthInfo(0).entries)
		EXPECT_EQ(entry.description.find("Governor"), std::string::npos) << entry.description;

	GameHandlerTestServer server(gameState(), matchOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	const auto before = town->dailyIncome()[EGameResID::GOLD];
	EXPECT_FALSE(handler.assignTownSteward(town->id, hero->id, matchOwner)) << "Stewards are governor-only";
	town->setVisitingHero(hero);
	EXPECT_FALSE(handler.assignTownSteward(town->id, hero->id, matchOwner)) << "Not even a resident one";
	town->setVisitingHero(nullptr);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], before);

	const auto resources = gameState()->getPlayerState(matchOwner)->resources;
	EXPECT_FALSE(handler.commissionGovernorProject(town->id, newHorizonsGovernors::ProjectType::FORTIFICATIONS,
		town->id, SpellID::NONE, matchOwner));
	EXPECT_FALSE(handler.commissionGovernorResearch(town->id, SpellID(SpellID::MAGIC_ARROW), matchOwner));
	EXPECT_EQ(gameState()->getPlayerState(matchOwner)->resources, resources);
	EXPECT_TRUE(map()->governorProject(town->id).empty());

	gameState()->day = 3;
	EXPECT_TRUE(newHorizonsGovernors::snapshotGovernorDawn(handler).empty());
	const auto experience = hero->exp;
	handler.advanceGovernorResearch();
	EXPECT_EQ(hero->exp, experience) << "No administrative experience without Governors";
	EXPECT_TRUE(gameState()->governorInterregnum.empty());
}

TEST_F(GovernorsMatchFixture, OnTownsKeepReducedHallsAndGovernorService)
{
	request = true;
	ASSERT_NO_FATAL_FAILURE(startGame());
	EXPECT_EQ(newHorizonsGovernors::buildingIncome(*town, BuildingID::TOWN_HALL)[EGameResID::GOLD], 500);
	EXPECT_EQ(town->getBuildingCost(BuildingID::CITY_HALL)[EGameResID::GOLD], 2500);
	GameHandlerTestServer server(gameState(), matchOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	EXPECT_FALSE(handler.assignTownSteward(town->id, hero->id, matchOwner)) << "A governor must be resident";
	town->setVisitingHero(hero);
	ASSERT_TRUE(handler.assignTownSteward(town->id, hero->id, matchOwner));
	gameState()->day = 3;
	EXPECT_EQ(newHorizonsGovernors::snapshotGovernorDawn(handler).size(), 1u);
}

TEST_F(GovernorsMatchFixture, RandomSpecializationsAndCivicAcademyFollowTheMatchRule)
{
	request = false;
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto installed = gameState()->getSettings().getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	ASSERT_FALSE(installed["definitions"]["civicAcademy"].isNull());
	JsonNode onlyAcademy;
	onlyAcademy["randomNoneWeight"].Integer() = 0;
	onlyAcademy["definitions"]["civicAcademy"] = installed["definitions"]["civicAcademy"];
	map()->overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, onlyAcademy);

	for(const bool governors : {false, true})
	{
		SCOPED_TRACE(governors);
		newHorizonsGovernors::applyGovernorsRequest(*map(), governors);
		neutralTown->setSpecializationId("");
		CRandomGenerator random(7);
		newHorizonsTowns::assignRandomSpecializations(*map(), random);
		EXPECT_EQ(neutralTown->getSpecializationId(), governors ? "civicAcademy" : "");
	}

	newHorizonsGovernors::applyGovernorsRequest(*map(), false);
	town->setSpecializationId("civicAcademy");
	EXPECT_FALSE(newHorizonsTowns::specialization(*town)) << "Town Development off has no specializations";
	newHorizonsGovernors::applyGovernorsRequest(*map(), true);
	ASSERT_TRUE(newHorizonsTowns::specialization(*town));
	EXPECT_FALSE(newHorizonsTowns::specialization(*town)->inactiveWithoutGovernors);
}

TEST_F(GovernorsMatchFixture, OffTownsHaveNoIntrinsicSpecializationIncomeOrGrowth)
{
	request = false;
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto gold = [this](const char * id)
	{
		town->setSpecializationId(id);
		return town->dailyIncome()[EGameResID::GOLD];
	};
	for(const bool governors : {false, true})
	{
		SCOPED_TRACE(governors);
		newHorizonsGovernors::applyGovernorsRequest(*map(), governors);
		EXPECT_EQ(gold("tradeCharter"), gold("") + (governors ? 150 : 0)) << "Trade Charter Gold";
		// Weekly growth reads the same specialization (TownRecruitmentGrowth.cpp).
		town->setSpecializationId("gargoyleMasons");
		const auto masons = newHorizonsTowns::specialization(*town);
		EXPECT_EQ(masons ? masons->weeklyGrowth : 0, governors ? 2 : 0) << "Faction growth specialization";
		town->setSpecializationId("civicAcademy");
		EXPECT_EQ(newHorizonsTowns::specialization(*town).has_value(), governors);
	}
}

TEST_F(GovernorsMatchFixture, OffRequestWithReleasedCapturesHasNoSpecializations)
{
	// Beta matches of formats 1190 to 1196 captured policy 2 with an Off request.
	request = false;
	releasedCaptures = true;
	ASSERT_NO_FATAL_FAILURE(startGame());
	for(const auto * id : {"civicAcademy", "tradeCharter"})
	{
		town->setSpecializationId(id);
		EXPECT_FALSE(newHorizonsTowns::specialization(*town)) << id;
	}
}

TEST_F(GovernorsMatchFixture, ReleasedCapturesKeepSpecializationsAndTheInactiveCivicAcademy)
{
	installedGovernors = false; // No Off request: the map itself disabled Governors.
	releasedCaptures = true;
	ASSERT_NO_FATAL_FAILURE(startGame());
	town->setSpecializationId("civicAcademy");
	const auto academy = newHorizonsTowns::specialization(*town);
	ASSERT_TRUE(academy);
	EXPECT_TRUE(academy->inactiveWithoutGovernors);
	EXPECT_NE(academy->description().find("no effect"), std::string::npos) << academy->description();
	const auto withoutSpecialty = town->dailyIncome()[EGameResID::GOLD];
	town->setSpecializationId("tradeCharter");
	ASSERT_TRUE(newHorizonsTowns::specialization(*town));
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], withoutSpecialty + 150);
}

TEST(GovernorsOptionSerialization, RequestRoundTripsOlderPacketsDropItAndUnknownValuesAreRejected)
{
	for(const auto value : {std::optional<bool>{}, std::optional(true), std::optional(false)})
	{
		ExtraOptionsInfo source;
		source.governors = value;
		CMemorySerializer wire;
		source.serialize(wire.oser);
		ExtraOptionsInfo target;
		target.serialize(wire.iser);
		EXPECT_EQ(target.governors, value);
	}
	ExtraOptionsInfo on;
	on.governors = true;
	CMemorySerializer older;
	older.oser.version = older.iser.version = PREVIOUS;
	ASSERT_NO_THROW(on.serialize(older.oser)) << "On is the meaning of an absent older field";
	ExtraOptionsInfo target;
	target.governors = false;
	target.serialize(older.iser);
	EXPECT_FALSE(target.governors);

	StartInfo start;
	start.mode = EStartMode::NEW_GAME;
	start.extraOptionsInfo.governors = false;
	CMemorySerializer startWire;
	startWire.oser.version = PREVIOUS;
	EXPECT_THROW(start.serialize(startWire.oser), std::runtime_error);
	EXPECT_TRUE(startWire.extractBuffer().empty());
	LobbyState lobby;
	lobby.si->extraOptionsInfo.governors = false;
	CMemorySerializer lobbyWire;
	lobbyWire.oser.version = PREVIOUS;
	EXPECT_THROW(lobby.serialize(lobbyWire.oser), std::runtime_error);
	EXPECT_TRUE(lobbyWire.extractBuffer().empty());

	CMemorySerializer forged;
	bool cheats = true, replay = false, record = false;
	std::optional<int32_t> neutral;
	std::optional<int32_t> leadership;
	std::optional<int32_t> governors = 2;
	forged.oser & cheats;
	forged.oser & replay;
	forged.oser & record;
	forged.oser & neutral;
	forged.oser & leadership;
	forged.oser & governors;
	ExtraOptionsInfo rejected;
	EXPECT_THROW(rejected.serialize(forged.iser), std::runtime_error);
}
