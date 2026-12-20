/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "../ReleasedEstatesCaptures.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/callback/EditorCallback.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTownHandler.h"
#include "../../lib/filesystem/CMemoryBuffer.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorAppointments.h"
#include "../../lib/mapObjects/GovernorExperience.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/TownDevelopment.h"
#include "../../lib/mapping/GovernorRules.h"
#include "../../lib/mapping/MapFormatJson.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/JsonDeserializer.h"
#include "../../lib/serializer/JsonSerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/GovernorProjectService.h"
#include "../../server/processors/TurnOrderProcessor.h"
#include "../../server/queries/MapQueries.h"
#include "../../server/queries/QueriesProcessor.h"

namespace
{
constexpr PlayerColor developmentOwner(0);
constexpr PlayerColor developmentOpponent(1);
const int3 developmentCastlePos{8, 10, 0};
const int3 developmentTowerPos{31, 31, 0};
const int3 initialGovernorPos{24, 10, 0};
const int3 successorGovernorPos{24, 15, 0};

TinyH3M::TinyH3MBuilder developmentMap()
{
	const CreatureID gremlin(CreatureID::decode("core:gremlin"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(developmentOwner).playerActive(developmentOpponent)
		.town(developmentCastlePos, FactionID::CASTLE, developmentOwner).townGarrison({})
		.town(developmentTowerPos, FactionID::TOWER, developmentOpponent).townGarrison({})
		.hero(initialGovernorPos, HeroTypeID(HeroTypeID::decode("core:orrin")), developmentOwner)
			.heroExperience(0).heroGarrison({{gremlin, 1}})
		.hero(successorGovernorPos, HeroTypeID(HeroTypeID::decode("core:valeska")), developmentOwner)
			.heroExperience(0).heroGarrison({{gremlin, 1}})
		.hero({30, 28, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), developmentOpponent)
			.heroExperience(0).heroGarrison({{gremlin, 1}});
	return builder;
}

class TownDevelopmentTest : public TinyMapGameTest
{
protected:
	CGTownInstance * castle = nullptr;
	CGHeroInstance * governor = nullptr;
	CGHeroInstance * successor = nullptr;
	std::string authoredSpecialization;
	bool authoredTownHall = false;
	bool legacyConstruction = false;
	bool governorsEnabled = true;

	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	void configurePlayer(PlayerSettings & settings) const override
	{
		if(authoredSpecialization == "tradeCharter")
			settings.handicap.percentIncome = 150;
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(governorsEnabled));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
		const JsonNode config(JsonPath::builtin("config/gameConfig"));
		const auto & towns = config["settings"]["towns"];
		auto governorRules = towns["governorRules"];
		if(legacyConstruction)
		{
			governorRules.Struct().erase("townExperienceBase");
			governorRules.Struct().erase("townExperiencePerLevel");
			governorRules.Struct().erase("terrainProvisioningVersion");
			governorRules.Struct().erase("terrainProvisioningTilesPerStep");
			governorRules.Struct().erase("cisternBufferPerStep");
			// A Beta 15 world also predates the project expansion policy.
			std::erase_if(governorRules.Struct(), [](const auto & rule) { return governors::projectExpansionRule(rule.first); });
			loaded->overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
			testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded); // Written at older formats.
		}
		else
		{
			loaded->overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, towns["specializations"]);
		}
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, governorRules);
		loaded->overrideGameSetting(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT, JsonNode(50));
		loaded->overrideGameSetting(EGameSettings::CREATURES_ALLOW_RANDOM_SPECIAL_WEEKS, JsonNode(false));
		for(auto * town : loaded->getObjects<CGTownInstance>())
		{
			town->removeAllBuildings();
			town->addBuilding(BuildingID::VILLAGE_HALL);
			if(town->anchorPos() == developmentCastlePos)
			{
				if(authoredTownHall)
					town->addBuilding(BuildingID::TOWN_HALL);
				town->setSpecializationId(authoredSpecialization);
			}
		}
	}

	void startGame(const std::string & specialty = std::string{})
	{
		authoredSpecialization = specialty;
		startWithMap(developmentMap());
		castle = expectAt<CGTownInstance>(developmentCastlePos);
		governor = findHeroAt(initialGovernorPos);
		successor = findHeroAt(successorGovernorPos);
		ASSERT_TRUE(castle && governor && successor);
	}

	void startTurn(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(developmentOwner);
		handler.turnOrder->addPlayer(developmentOpponent);
		handler.turnOrder->onGameStarted();
		ASSERT_TRUE(handler.turnOrder->isPlayerMakingTurn(developmentOwner));
		handler.onAdvInterfaceReady(developmentOwner);
	}

	void placeGovernor(CGameHandler & handler, CGHeroInstance * hero)
	{
		handler.changeObjPos(hero->id, castle->visitablePos(), developmentOwner);
		castle->setVisitingHero(hero);
	}
};
}

TEST_F(TownDevelopmentTest, ConstructionUpgradeAndRazeChangeDerivedLevel)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	EXPECT_EQ(newHorizonsTowns::developmentLevel(*castle), 1);
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::FORT, true));
	const auto fortified = newHorizonsTowns::developmentLevel(*castle);
	EXPECT_GT(fortified, 1);
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::CITADEL, true));
	EXPECT_GT(newHorizonsTowns::developmentLevel(*castle), fortified);
	ASSERT_TRUE(handler.razeStructure(castle->id, BuildingID::CITADEL));
	EXPECT_EQ(newHorizonsTowns::developmentLevel(*castle), fortified);
	ASSERT_TRUE(handler.razeStructure(castle->id, BuildingID::FORT));
	EXPECT_EQ(newHorizonsTowns::developmentLevel(*castle), 1);
}

TEST_F(TownDevelopmentTest, EveryNativeFactionUsesTheSameDevelopmentBounds)
{
	size_t factions = 0;
	for(const auto & faction : LIBRARY->townh->objects)
	{
		if(!faction || !faction->town)
			continue;
		SCOPED_TRACE(faction->getJsonKey());
		CGTownInstance town(gameState().get());
		town.ID = Obj::TOWN;
		town.subID = MapObjectSubID(faction->getId().getNum());
		EXPECT_EQ(newHorizonsTowns::developmentLevel(town), 1);
		for(const auto & [id, building] : faction->town->buildings)
			if(building->developmentPoints > 0)
				town.addBuilding(id);
		EXPECT_EQ(newHorizonsTowns::developmentLevel(town), 30);
		++factions;
	}
	EXPECT_GE(factions, 9u);
}

TEST_F(TownDevelopmentTest, AuthoredSpecializationRoundTripsThroughTheMapArchive)
{
	MapServiceTinyH3M mapService(developmentMap().build(), nullptr);
	EditorCallback sourceCallback(nullptr);
	auto source = mapService.loadMap(ResourcePath(""), &sourceCallback);
	ASSERT_NE(source, nullptr);
	sourceCallback.setMap(source.get());
	JsonNode legacyGovernorRules;
	legacyGovernorRules.Struct();
	source->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, legacyGovernorRules);
	auto towns = source->getObjects<CGTownInstance>();
	ASSERT_EQ(towns.size(), 2u);
	ASSERT_EQ(towns[0]->getFactionID(), FactionID::CASTLE);

	JsonNode serialized;
	JsonSerializer writer(nullptr, serialized);
	towns[0]->CGObjectInstance::serializeJson(writer);
	ASSERT_TRUE(serialized["options"]["specialization"].isNull());
	serialized["options"]["specialization"].String() = "archeryRange";
	JsonDeserializer reader(nullptr, serialized);
	towns[0]->CGObjectInstance::serializeJson(reader);
	ASSERT_EQ(towns[0]->getSpecializationId(), "archeryRange");

	CMemoryBuffer buffer;
	{
		CMapSaverJson saver(&buffer);
		saver.saveMap(source);
	}
	buffer.seek(0);
	EditorCallback restoredCallback(nullptr);
	CMapLoaderJson loader(&buffer);
	auto restored = loader.loadMap(&restoredCallback);
	ASSERT_NE(restored, nullptr);
	restoredCallback.setMap(restored.get());
	EXPECT_EQ(loader.fileVersionMajor, CMapFormatJson::VERSION_MAJOR_WITH_TOWN_SPECIALIZATIONS);
	const auto restoredTowns = restored->getObjects<CGTownInstance>();
	ASSERT_EQ(restoredTowns.size(), 2u);
	EXPECT_EQ(restoredTowns[0]->getSpecializationId(), "archeryRange");
	EXPECT_TRUE(restoredTowns[1]->getSpecializationId().empty());
}

TEST_F(TownDevelopmentTest, TradeCharterIncomeAndDevelopmentFollowTheTownAfterCaptureAndSave)
{
	ASSERT_NO_FATAL_FAILURE(startGame("tradeCharter"));
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	const auto castleId = castle->id;
	castle->setSpecializationId("");
	const auto baseline = castle->dailyIncome();
	castle->setSpecializationId("tradeCharter");
	EXPECT_EQ(castle->dailyIncome()[GameResID::GOLD], baseline[GameResID::GOLD] + 225);
	ASSERT_TRUE(handler.buildStructure(castleId, BuildingID::FORT, true));
	const auto level = newHorizonsTowns::developmentLevel(*castle);
	const auto totalIncome = castle->dailyIncome();
	const auto * oldOwner = gameState()->getPlayerState(developmentOwner);
	const auto * newOwner = gameState()->getPlayerState(developmentOpponent);
	const auto oldOwnerIncome = oldOwner->dailyResourceIncome();
	const auto newOwnerIncome = newOwner->dailyResourceIncome();
	handler.setOwner(castle, developmentOpponent);
	EXPECT_EQ(oldOwner->dailyResourceIncome(), oldOwnerIncome - totalIncome);
	EXPECT_EQ(newOwner->dailyResourceIncome(), newOwnerIncome + totalIncome);
	handler.onNewTurn();
	const auto beforeIncome = newOwner->resources;
	const auto expectedIncome = newOwner->dailyResourceIncome();
	handler.onNewTurn();
	EXPECT_EQ(newOwner->resources, beforeIncome + expectedIncome);

	CMemorySerializer previous;
	previous.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS;
	EXPECT_THROW(previous.oser & *map(), std::runtime_error);
	EXPECT_TRUE(previous.extractBuffer().empty());

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * restoredTown = restored->getTown(castleId);
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_EQ(restoredTown->getOwner(), developmentOpponent);
	EXPECT_EQ(restoredTown->getSpecializationId(), "tradeCharter");
	EXPECT_EQ(restoredTown->dailyIncome(), totalIncome);
	EXPECT_EQ(newHorizonsTowns::developmentLevel(*restoredTown), level);
}

TEST_F(TownDevelopmentTest, ArcheryRangeAddsFlatGrowthThroughTheDwellingUpgrade)
{
	ASSERT_NO_FATAL_FAILURE(startGame("archeryRange"));
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	constexpr int archerRow = 1;
	castle->setSpecializationId("archeryRange");
	EXPECT_EQ(castle->creatureGrowth(archerRow), 0);
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::FORT, true));
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::CITADEL, true));
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::CASTLE, true));
	for(const auto id : {BuildingID::DWELL_LVL_2, BuildingID::DWELL_LVL_2_UP})
	{
		ASSERT_TRUE(handler.buildStructure(castle->id, id, true));
		const auto specialized = castle->getGrowthInfo(archerRow);
		castle->setSpecializationId("");
		const auto baseline = castle->getGrowthInfo(archerRow);
		ASSERT_GT(baseline.unscaledGrowth(), 0);
		EXPECT_EQ(specialized.unscaledGrowth(), baseline.unscaledGrowth() + 2);
		EXPECT_EQ(specialized.totalGrowth(), baseline.totalGrowth() + 1);
		castle->setSpecializationId("archeryRange");
	}

	const auto expectedGrowth = castle->creatureGrowth(archerRow);
	const auto firstWeek = gameState()->getCalendar().getDaysInWeek();
	while(gameState()->day < firstWeek)
		handler.onNewTurn();
	const auto stockBefore = castle->creatures.at(archerRow).first;
	handler.onNewTurn();
	EXPECT_EQ(castle->creatures.at(archerRow).first, stockBefore + expectedGrowth);

	auto * tower = expectAt<CGTownInstance>(developmentTowerPos);
	ASSERT_NE(tower, nullptr);
	ASSERT_TRUE(handler.buildStructure(tower->id, BuildingID::DWELL_LVL_2, true));
	const auto towerGrowth = tower->creatureGrowth(archerRow);
	tower->setSpecializationId("archeryRange");
	EXPECT_THROW(tower->creatureGrowth(archerRow), std::runtime_error);
	tower->setSpecializationId("");
	EXPECT_EQ(tower->creatureGrowth(archerRow), towerGrowth);
}

TEST_F(TownDevelopmentTest, DawnSnapshotKeepsTheEarlierDevelopmentExperienceUntilTheNextDawn)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	placeGovernor(handler, governor);
	ASSERT_TRUE(handler.assignTownSteward(castle->id, governor->id, developmentOwner));
	const auto snapshots = newHorizonsGovernors::snapshotGovernorDawn(handler);
	ASSERT_EQ(snapshots.size(), 1u);
	const auto before = governor->exp;
	const auto earlierAward = snapshots.front().experience;

	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::FORT, true));
	const auto laterAward = newHorizonsGovernors::serviceExperience(*castle, *governor);
	ASSERT_GT(laterAward, earlierAward);
	// Advance the calendar alone to exercise the settlement captured before construction.
	gameState()->day = snapshots.front().day;
	newHorizonsGovernors::settleGovernorDawn(handler, snapshots);
	EXPECT_EQ(governor->exp, before + earlierAward);
	newHorizonsGovernors::settleGovernorDawn(handler, snapshots);
	EXPECT_EQ(governor->exp, before + earlierAward);

	handler.onNewTurn();
	EXPECT_EQ(governor->exp, before + earlierAward + laterAward);
}

TEST_F(TownDevelopmentTest, DawnUsesDevelopmentSpecializationAndLearningInTheOrdinaryLevelUp)
{
	ASSERT_NO_FATAL_FAILURE(startGame("civicAcademy"));
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	placeGovernor(handler, governor);
	ASSERT_TRUE(handler.assignTownSteward(castle->id, governor->id, developmentOwner));
	const auto learning = SecondarySkill(SecondarySkill::decode("new-horizons:learning"));
	governor->setSecSkillLevel(learning, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	castle->setSpecializationId("");
	const auto low = newHorizonsGovernors::serviceExperienceBreakdown(*castle, *governor);
	ASSERT_TRUE(low.usesTownDevelopment);
	EXPECT_EQ(low.base, 55);
	EXPECT_EQ(low.development, 7);
	EXPECT_EQ(low.specialization, 0);

	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::FORT, true));
	castle->setSpecializationId("civicAcademy");
	const auto quote = newHorizonsGovernors::serviceExperienceBreakdown(*castle, *governor);
	EXPECT_EQ(quote.development, 7 * newHorizonsTowns::developmentLevel(*castle));
	EXPECT_GT(quote.development, low.development);
	EXPECT_EQ(quote.specialization, 40);
	const auto beforeLearning = quote.base + quote.development + quote.specialization;
	EXPECT_GT(quote.learning, 0);
	EXPECT_EQ(quote.total, governor->calculateXp(beforeLearning));
	EXPECT_EQ(quote.total, beforeLearning + quote.learning);

	governor->setExperience(999, ChangeValueMode::ABSOLUTE);
	const auto before = governor->exp;
	ASSERT_EQ(governor->level, 1u);
	const auto snapshots = newHorizonsGovernors::snapshotGovernorDawn(handler);
	ASSERT_EQ(snapshots.size(), 1u);
	EXPECT_EQ(snapshots.front().experience, quote.total);
	handler.onNewTurn();
	EXPECT_EQ(governor->exp, before + quote.total);
	newHorizonsGovernors::settleGovernorDawn(handler, snapshots);
	EXPECT_EQ(governor->exp, before + quote.total);

	handler.onPlayerTurnStarted(developmentOwner);
	const auto level = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(handler.queries->topQuery(developmentOwner));
	ASSERT_TRUE(level);
	EXPECT_TRUE(level->prompted);
	EXPECT_EQ(level->hero, governor);
	EXPECT_EQ(governor->level, 2u);
}

TEST_F(TownDevelopmentTest, ReassignmentKeepsDawnReceiptsAndAwardsOnlyTheServingHero)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	placeGovernor(handler, governor);
	ASSERT_TRUE(handler.assignTownSteward(castle->id, governor->id, developmentOwner));
	const auto original = newHorizonsGovernors::snapshotGovernorDawn(handler);
	ASSERT_EQ(original.size(), 1u);
	handler.onNewTurn();
	const auto oldExperience = governor->exp;
	ASSERT_GT(oldExperience, 0);
	const auto settledDay = map()->governorLastServiceDay(castle->id);

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	GameHandlerTestServer restoredServer(restored, developmentOwner);
	CGameHandler restoredHandler(restoredServer, restored);
	newHorizonsGovernors::settleGovernorDawn(restoredHandler, original);
	EXPECT_EQ(restored->getMap().governorLastServiceDay(castle->id), settledDay);
	EXPECT_EQ(restored->getHero(governor->id)->exp, oldExperience);

	ASSERT_TRUE(handler.assignTownSteward(castle->id, ObjectInstanceID::NONE, developmentOwner));
	castle->setVisitingHero(nullptr);
	handler.changeObjPos(governor->id, initialGovernorPos, developmentOwner);
	placeGovernor(handler, successor);
	const auto newExperience = successor->exp;
	EXPECT_FALSE(handler.assignTownSteward(castle->id, successor->id, developmentOwner));
	newHorizonsGovernors::settleGovernorDawn(handler, original);
	EXPECT_EQ(governor->exp, oldExperience);
	EXPECT_EQ(successor->exp, newExperience);
	EXPECT_EQ(map()->governorLastServiceDay(castle->id), settledDay);

	const auto readyDay = newHorizonsGovernors::townAppointmentReadyDay(*castle);
	while(gameState()->day < readyDay)
		handler.onNewTurn();
	EXPECT_EQ(successor->exp, newExperience);
	ASSERT_TRUE(handler.assignTownSteward(castle->id, successor->id, developmentOwner));
	const auto award = newHorizonsGovernors::serviceExperience(*castle, *successor);
	handler.onNewTurn();
	EXPECT_EQ(governor->exp, oldExperience);
	EXPECT_EQ(successor->exp, newExperience + award);

	const auto interrupted = newHorizonsGovernors::snapshotGovernorDawn(handler);
	ASSERT_EQ(interrupted.size(), 1u);
	castle->setVisitingHero(nullptr);
	handler.setOwner(castle, developmentOpponent);
	EXPECT_EQ(newHorizonsEstates::townSteward(*castle), nullptr);
	const auto afterCapture = successor->exp;
	handler.onNewTurn();
	newHorizonsGovernors::settleGovernorDawn(handler, interrupted);
	EXPECT_EQ(successor->exp, afterCapture);
}

namespace
{
std::set<BuildingID> reachableBuildings(const CFaction & faction, bool coast, bool capitol, bool checkThresholds)
{
	CGTownInstance town(nullptr);
	town.ID = Obj::TOWN;
	town.subID = MapObjectSubID(faction.getId().getNum());
	town.addBuilding(BuildingID::VILLAGE_HALL);
	const auto requirementMet = [&town](BuildingID building) { return town.hasBuilt(building); };
	bool found = true;
	while(found)
	{
		found = false;
		for(const auto & [id, building] : faction.town->buildings)
		{
			if(!building || town.hasBuilt(id) || (id == BuildingID::SHIPYARD && !coast) || (id == BuildingID::CAPITOL && !capitol))
				continue;
			if(building->mode != CBuilding::BUILD_NORMAL && building->mode != CBuilding::BUILD_AUTO)
				continue;
			if(checkThresholds && newHorizonsTowns::developmentLevel(town) < building->requiredTownLevel)
				continue;
			if(!town.genBuildingRequirements(id).test(requirementMet))
				continue;
			town.addBuilding(id);
			found = true;
		}
	}
	return town.getBuildings();
}
}

TEST_F(TownDevelopmentTest, ThresholdsDoNotBlockPreviouslyReachableBuildingsAcrossFactionTrees)
{
	int checked = 0;
	for(const auto & faction : LIBRARY->townh->objects)
	{
		if(!faction || !faction->town)
			continue;
		SCOPED_TRACE(faction->getJsonKey());
		for(const bool coast : {false, true})
			for(const bool capitol : {false, true})
			{
				SCOPED_TRACE(::testing::Message() << "coast=" << coast << " capitol=" << capitol);
				const auto ordinary = reachableBuildings(*faction, coast, capitol, false);
				const auto withThresholds = reachableBuildings(*faction, coast, capitol, true);
				EXPECT_EQ(withThresholds, ordinary);
				EXPECT_TRUE(withThresholds.contains(BuildingID::TOWN_HALL));
				++checked;
			}
	}
	EXPECT_GE(checked, 36);
}

TEST_F(TownDevelopmentTest, ConstructionThresholdBlocksPaymentAndSupportsTheExactRequiredLevel)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	const BuildingID hall = BuildingID::TOWN_HALL;
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::TAVERN, true));
	const auto requiredLevel = newHorizonsTowns::requiredConstructionLevel(*castle, *castle->getTown()->buildings.at(hall));
	ASSERT_EQ(requiredLevel, 3);
	ASSERT_LT(newHorizonsTowns::developmentLevel(*castle), requiredLevel);
	const auto * player = gameState()->getPlayerState(developmentOwner);
	const auto before = player->resources;

	EXPECT_EQ(gameState()->canBuildStructure(castle, hall), EBuildingState::TOWN_LEVEL_REQUIRED);
	EXPECT_FALSE(handler.buildStructure(castle->id, hall));
	EXPECT_FALSE(castle->hasBuilt(hall));
	EXPECT_EQ(player->resources, before);
	EXPECT_EQ(castle->built, 0);

	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::FORT, true));
	ASSERT_EQ(newHorizonsTowns::developmentLevel(*castle), requiredLevel);
	EXPECT_EQ(gameState()->canBuildStructure(castle, hall), EBuildingState::ALLOWED);
	ASSERT_TRUE(handler.razeStructure(castle->id, BuildingID::FORT));
	EXPECT_EQ(gameState()->canBuildStructure(castle, hall), EBuildingState::TOWN_LEVEL_REQUIRED);
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::FORT, true));
	const auto cost = castle->getBuildingCost(hall);
	ASSERT_TRUE(handler.buildStructure(castle->id, hall));
	EXPECT_TRUE(castle->hasBuilt(hall));
	EXPECT_EQ(player->resources, before - cost);
}

TEST_F(TownDevelopmentTest, GovernorsOffRemovesTownLevelConstructionThresholds)
{
	governorsEnabled = false;
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	const BuildingID hall = BuildingID::TOWN_HALL;
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::TAVERN, true));
	ASSERT_LT(newHorizonsTowns::developmentLevel(*castle), castle->getTown()->buildings.at(hall)->requiredTownLevel);
	EXPECT_EQ(newHorizonsTowns::requiredConstructionLevel(*castle, *castle->getTown()->buildings.at(hall)), 1);

	EXPECT_EQ(gameState()->canBuildStructure(castle, hall), EBuildingState::ALLOWED);
	ASSERT_TRUE(handler.buildStructure(castle->id, hall));
	EXPECT_TRUE(castle->hasBuilt(hall));
}

TEST_F(TownDevelopmentTest, AuthoredAndForcedBuildingsBypassConstructionThresholds)
{
	authoredTownHall = true;
	ASSERT_NO_FATAL_FAILURE(startGame());
	EXPECT_TRUE(castle->hasBuilt(BuildingID::TOWN_HALL));
	EXPECT_LT(newHorizonsTowns::developmentLevel(*castle),
		castle->getTown()->buildings.at(BuildingID::TOWN_HALL)->requiredTownLevel);

	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::FORT, true));
	const BuildingID citadel = BuildingID::CITADEL;
	ASSERT_LT(newHorizonsTowns::developmentLevel(*castle),
		newHorizonsTowns::requiredConstructionLevel(*castle, *castle->getTown()->buildings.at(citadel)));
	EXPECT_EQ(gameState()->canBuildStructure(castle, citadel), EBuildingState::TOWN_LEVEL_REQUIRED);
	ASSERT_TRUE(handler.buildStructure(castle->id, citadel, true));
	EXPECT_TRUE(castle->hasBuilt(citadel));
}

TEST_F(TownDevelopmentTest, Beta15WorldRoundTripKeepsHallExperienceAndLowLevelConstructionAvailable)
{
	legacyConstruction = true;
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), developmentOwner);
	CGameHandler handler(server, gameState());
	const BuildingID hall = BuildingID::TOWN_HALL;
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::TAVERN, true));
	ASSERT_LT(newHorizonsTowns::developmentLevel(*castle), castle->getTown()->buildings.at(hall)->requiredTownLevel);
	ASSERT_EQ(gameState()->canBuildStructure(castle, hall), EBuildingState::ALLOWED);

	const auto legacyExperience = newHorizonsGovernors::serviceExperienceBreakdown(*castle, *governor);
	EXPECT_FALSE(legacyExperience.usesTownDevelopment);
	EXPECT_EQ(legacyExperience.base, 50);
	EXPECT_EQ(legacyExperience.development, 0);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(developmentOwner), 1000);

	constexpr auto previous = ESerializationVersion::NEW_HORIZONS_FIRST_TAVERN_HIRE;
	CMemorySerializer oldWorld;
	oldWorld.oser.version = previous;
	ASSERT_NO_THROW(oldWorld.oser & *gameState());
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	ASSERT_NO_THROW(restored->loadReplaySnapshot(ReplayPayload(oldWorld.extractBuffer(), previous)));
	const auto * restoredCastle = restored->getTown(castle->id);
	ASSERT_NE(restoredCastle, nullptr);
	EXPECT_EQ(restored->canBuildStructure(restoredCastle, hall), EBuildingState::ALLOWED);
	const auto * restoredGovernor = restored->getHero(governor->id);
	ASSERT_NE(restoredGovernor, nullptr);
	const auto restoredExperience = newHorizonsGovernors::serviceExperienceBreakdown(*restoredCastle, *restoredGovernor);
	EXPECT_FALSE(restoredExperience.usesTownDevelopment);
	EXPECT_EQ(restoredExperience.total, legacyExperience.total);
	EXPECT_EQ(restored->getHeroRecruitmentGoldCost(developmentOwner), 1000);

	// An earlier stream with no policy row must also discard today's installed default.
	const JsonNode config(JsonPath::builtin("config/gameConfig"));
	GameSettings uncaptured;
	uncaptured.loadBase(config["settings"]);
	ASSERT_TRUE(uncaptured.getBoolean(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES));
	CMemorySerializer oldSettings;
	oldSettings.oser.version = previous;
	oldSettings.iser.version = previous;
	oldSettings.oser & uncaptured;
	oldSettings.iser & uncaptured;
	EXPECT_FALSE(uncaptured.getBoolean(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES));
}
