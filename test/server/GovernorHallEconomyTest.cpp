/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsEstatesFixture.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTownHandler.h"
#include "../../lib/mapObjects/GovernorHallEconomy.h"
#include "../../lib/mapObjects/TownSpecialization.h"

namespace
{
class GovernorHallEconomyTest : public estatesTest::Fixture
{
protected:
	bool halfHalls = true;

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		// The assertions compare hall production with total town income. A
		// randomly assigned Trade Charter adds independent income to the total.
		loaded->overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, JsonNode(JsonMap{}));
		JsonNode rules;
		rules.Struct();
		if(halfHalls)
		{
			rules["hallIncomePercent"].Integer() = 50;
			rules["hallCostPercent"].Integer() = 50;
		}
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
		loaded->overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
	}

	void useVillageHall()
	{
		for(const auto id : {BuildingID::TOWN_HALL, BuildingID::CITY_HALL, BuildingID::CAPITOL})
			town->removeBuilding(id);
		town->addBuilding(BuildingID::VILLAGE_HALL);
		EXPECT_FALSE(newHorizonsTowns::specialization(*town));
	}
};

class LegacyGovernorHallEconomyTest : public GovernorHallEconomyTest
{
protected:
	LegacyGovernorHallEconomyTest() { halfHalls = false; }
};
}

TEST_F(GovernorHallEconomyTest, HalvesEveryHallAndUsesOnlyTheHighestBuiltIncome)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	useVillageHall();
	for(int level = 0; level < 4; ++level)
	{
		const BuildingID hall(BuildingID::VILLAGE_HALL + level);
		const int expectedIncome = 250 << level;
		town->addBuilding(hall);
		EXPECT_EQ(newHorizonsGovernors::buildingIncome(*town, hall)[EGameResID::GOLD], expectedIncome);
		EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], expectedIncome);
		if(level > 0)
			EXPECT_EQ(town->getBuildingCost(hall)[EGameResID::GOLD], 1250 << (level - 1));
	}
	const BuildingID silo(BuildingID::RESOURCE_SILO);
	EXPECT_EQ(newHorizonsGovernors::buildingIncome(*town, silo), town->getTown()->buildings.at(silo)->produce);
	EXPECT_EQ(town->getBuildingCost(silo), town->getTown()->buildings.at(silo)->resources);
	town->addBuilding(silo);
	EXPECT_EQ(town->dailyIncome()[EGameResID::WOOD], 1);
	EXPECT_EQ(town->dailyIncome()[EGameResID::ORE], 1);
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], 2000);
}

TEST_F(GovernorHallEconomyTest, NormalBuildRequiresTheQuotedAmountAndChargesItOnce)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	useVillageHall();
	for(const auto prerequisite : {BuildingID::TAVERN, BuildingID::MAGES_GUILD_1,
		BuildingID::MARKETPLACE, BuildingID::BLACKSMITH, BuildingID::FORT,
		BuildingID::CITADEL, BuildingID::CASTLE})
		town->addBuilding(prerequisite);
	GameHandlerTestServer server(gameState(), estatesTest::PLAYER);
	CGameHandler handler(server, gameState());
	for(int level = 1; level < 4; ++level)
	{
		const BuildingID hall(BuildingID::VILLAGE_HALL + level);
		town->built = 0;
		const auto quote = town->getBuildingCost(hall);
		auto insufficient = quote;
		--insufficient[EGameResID::GOLD];
		setResources(handler, insufficient);
		EXPECT_EQ(handler.gameState().canBuildStructure(town, hall), EBuildingState::NO_RESOURCES);
		EXPECT_FALSE(handler.buildStructure(town->id, hall));
		EXPECT_FALSE(town->hasBuilt(hall));
		EXPECT_EQ(gameState()->getPlayerState(estatesTest::PLAYER)->resources, insufficient);
		setResources(handler, quote);
		ASSERT_EQ(handler.gameState().canBuildStructure(town, hall), EBuildingState::ALLOWED);
		ASSERT_TRUE(handler.buildStructure(town->id, hall));
		EXPECT_TRUE(town->hasBuilt(hall));
		EXPECT_TRUE(gameState()->getPlayerState(estatesTest::PLAYER)->resources.empty());
		EXPECT_FALSE(handler.buildStructure(town->id, hall));
		EXPECT_TRUE(gameState()->getPlayerState(estatesTest::PLAYER)->resources.empty());
	}
}

TEST_F(GovernorHallEconomyTest, ArchitectDiscountFollowsTheHalvedPriceAndIncomeHandicapFollowsHallScaling)
{
	incomePercent = 75;
	ASSERT_NO_FATAL_FAILURE(startGame());
	useVillageHall();
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], 188);
	ASSERT_NO_FATAL_FAILURE(select(first, "taxCollector", "architect"));
	const BuildingID hall(BuildingID::TOWN_HALL);
	const auto base = town->getBuildingCost(hall);
	EXPECT_EQ(base[EGameResID::GOLD], 1250);
	town->setVisitingHero(first);
	EXPECT_EQ(town->getBuildingCost(hall), newHorizonsEstates::buildingCost(base, true));
	EXPECT_EQ(town->getBuildingCost(hall)[EGameResID::GOLD], 1000);
}

TEST_F(GovernorHallEconomyTest, SaveReloadKeepsCapturedHallPricesAndProduction)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	useVillageHall();
	town->addBuilding(BuildingID::TOWN_HALL);
	const auto quote = town->getBuildingCost(BuildingID::CITY_HALL);
	const auto income = town->dailyIncome();
	auto restored = std::make_unique<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * copy = restored->getTown(town->id);
	ASSERT_NE(copy, nullptr);
	EXPECT_EQ(copy->getBuildingCost(BuildingID::CITY_HALL), quote);
	EXPECT_EQ(copy->dailyIncome(), income);
	EXPECT_EQ(copy->dailyIncome()[EGameResID::GOLD], 500);
	EXPECT_EQ(restored->getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["hallIncomePercent"].Integer(), 50);
}

TEST_F(LegacyGovernorHallEconomyTest, AbsentSavedHallRulesKeepHistoricalEconomyThroughReload)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	useVillageHall();
	town->addBuilding(BuildingID::TOWN_HALL);
	EXPECT_EQ(town->getBuildingCost(BuildingID::CITY_HALL)[EGameResID::GOLD], 5000);
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], 1000);
	auto restored = std::make_unique<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * copy = restored->getTown(town->id);
	ASSERT_NE(copy, nullptr);
	EXPECT_EQ(copy->getBuildingCost(BuildingID::CITY_HALL)[EGameResID::GOLD], 5000);
	EXPECT_EQ(copy->dailyIncome()[EGameResID::GOLD], 1000);
	EXPECT_TRUE(restored->getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["hallIncomePercent"].isNull());
}
