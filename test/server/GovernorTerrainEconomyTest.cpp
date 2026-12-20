/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/entities/hero/NewHorizonsHoardedPower.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/mapObjects/TownIncomeBreakdown.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/modding/CModHandler.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

#include <array>

namespace
{
using namespace newHorizonsGovernors;
const PlayerColor terrainOwner(0);
const PlayerColor terrainEnemy(1);

class GovernorTerrainEconomyTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
	int incomePercent = 100;
	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	void configurePlayer(PlayerSettings & settings) const override
	{
		settings.handicap.percentIncome = incomePercent;
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		JsonNode rules;
		rules["projectTrackVersion"].Integer() = 2;
		rules["hallIncomePercent"].Integer() = 50;
		rules["hallCostPercent"].Integer() = 50;
		rules["fortHpPerGrade"].Integer() = 50;
		for(const int radius : {5, 7, 9, 11})
			rules["initialRadii"].Vector().emplace_back(static_cast<int64_t>(radius));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}

	void startGame()
	{
		const CreatureID gremlin(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(terrainOwner).playerActive(terrainEnemy)
			.town({10, 10, 0}, FactionID::TOWER, terrainOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, terrainEnemy).townGarrison({})
			.hero({24, 24, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), terrainOwner)
				.heroGarrison({{gremlin, 1}}).heroSpells({})
				.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
			.hero({29, 29, 0}, HeroTypeID(0), terrainEnemy).heroGarrison({{gremlin, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({10, 10, 0});
		governor = findHeroAt({24, 24, 0});
		ASSERT_TRUE(town && governor);
		ASSERT_TRUE(projectTracksEnabled(*town->cb));
	}

	std::vector<int3> fertileTiles() const
	{
		std::vector<int3> result;
		for(const auto & position : map()->governorJurisdictionTiles(town->id))
			if(isFertileGovernorTile(*town, position))
				result.push_back(position);
		return result;
	}

	void appoint(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(terrainOwner);
		handler.turnOrder->addPlayer(terrainEnemy);
		handler.turnOrder->onGameStarted();
		handler.changeObjPos(governor->id, town->visitablePos(), terrainOwner);
		town->setVisitingHero(governor);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, terrainOwner));
	}

	void camp(CGameHandler & handler, const int3 & position)
	{
		town->setVisitingHero(nullptr);
		handler.changeObjPos(governor->id, position, terrainOwner);
	}
};
}

TEST_F(GovernorTerrainEconomyTest, PastureRanksCapIncomeAndSaltQuotesAccountForSpareCapacity)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto tiles = fertileTiles();
	ASSERT_GT(tiles.size(), 40u);
	EXPECT_EQ(pastureDailyGold(*town, 0), 0);
	EXPECT_EQ(pastureDailyGold(*town, 1), 60);
	EXPECT_EQ(pastureDailyGold(*town, 3), 200);
	EXPECT_EQ(pastureDailyGold(*town, 5), 400);
	const std::array<int3, 1> oneSalted{tiles.front()};
	EXPECT_EQ(pastureDailyGold(*town, 5, oneSalted), 400);
	const std::vector<int3> saltedTiles(tiles.begin() + 5, tiles.end());
	map()->applyGovernorLandUse(town->id, saltedTiles, true);
	EXPECT_EQ(pastureDailyGold(*town, 5), 50);
	EXPECT_EQ(pastureDailyGold(*town, 5, oneSalted), 40);
	const std::array<int3, 1> oneReclaimed{tiles.back()};
	EXPECT_EQ(pastureDailyGold(*town, 5, {}, oneReclaimed), 60);
	EXPECT_FALSE(isFertileGovernorTile(*town, town->visitablePos()));
	map()->getTile(tiles.front()).roadType = RoadId::DIRT_ROAD;
	EXPECT_FALSE(isFertileGovernorTile(*town, tiles.front()));
}

TEST_F(GovernorTerrainEconomyTest, FisheryNeedsClaimedAccessibleShoreAndCountsWaterOnlyOnce)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	int3 center(-1, -1, -1);
	for(const auto & position : fertileTiles())
	{
		bool surroundedByGrass = true;
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
				surroundedByGrass &= isFertileGovernorTile(*town, position + int3(dx, dy, 0));
		if(surroundedByGrass)
		{
			center = position;
			break;
		}
	}
	ASSERT_TRUE(map()->isInTheMap(center));
	map()->getTile(center).terrainType = ETerrainId::WATER;
	EXPECT_EQ(terrainEligibleTiles(*town, ProjectType::FISHERY), 1);
	EXPECT_EQ(fisheryDailyGold(*town, 5), 10);
	const auto quote = terrainProjectQuote(*town, ProjectType::FISHERY);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->dailyIncomeIncrease[GameResID::GOLD], 10);
	EXPECT_NE(quote->effectDescription.find("1 claimed shoreline water tiles. Capacity 0 -> 6 tiles."), std::string::npos);
	EXPECT_NE(quote->effectDescription.find("Fishery income before handicap 0 -> 10 Gold per day."), std::string::npos);
	for(int dy = -1; dy <= 1; ++dy)
		for(int dx = -1; dx <= 1; ++dx)
			if(dx != 0 || dy != 0)
				map()->getTile(center + int3(dx, dy, 0)).terrainType = ETerrainId::ROCK;
	EXPECT_EQ(terrainEligibleTiles(*town, ProjectType::FISHERY), 0);
	EXPECT_FALSE(terrainProjectQuote(*town, ProjectType::FISHERY));
}

TEST_F(GovernorTerrainEconomyTest, RevenueAndQuarryOperateWhileGovernorCampsInsideAndPauseOutside)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), terrainOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto tiles = fertileTiles();
	ASSERT_GT(tiles.size(), 40u);
	const auto campPosition = tiles.front();
	map()->getTile(tiles.back()).terrainType = ETerrainId::ROUGH;
	map()->storeGovernorProjectRank(ProjectType::PASTURES, town->id, 5);
	map()->storeGovernorProjectRank(ProjectType::STONE_QUARRY, town->id, 5);
	const auto income = terrainDailyGold(*town);
	EXPECT_EQ(income, 400);
	ResourceSet cost;
	cost[GameResID::GOLD] = 1234;
	cost[GameResID::ORE] = 3;
	EXPECT_EQ(applyQuarryConstructionDiscount(*town, cost)[GameResID::ORE], 2);
	ASSERT_NO_FATAL_FAILURE(camp(handler, campPosition));
	EXPECT_TRUE(isFertileGovernorTile(*town, campPosition));
	EXPECT_EQ(terrainDailyGold(*town), income);
	EXPECT_EQ(applyQuarryConstructionDiscount(*town, cost)[GameResID::GOLD], 1234);
	ASSERT_NO_FATAL_FAILURE(camp(handler, {24, 24, 0}));
	EXPECT_EQ(terrainDailyGold(*town), 0);
	EXPECT_EQ(applyQuarryConstructionDiscount(*town, cost), cost);
	EXPECT_EQ(map()->governorProjectRank(ProjectType::PASTURES, town->id), 5);
}

TEST_F(GovernorTerrainEconomyTest, CisternRecoveryUsesSandAndOnlyFillsNormalManaAtCompletedDawn)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), terrainOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto position = fertileTiles().front();
	map()->getTile(position).terrainType = ETerrainId::SAND;
	map()->storeGovernorProjectRank(ProjectType::CISTERNS, town->id, 5);
	ASSERT_NO_FATAL_FAILURE(camp(handler, position));
	EXPECT_EQ(cisternManaRecovery(*governor), 10);
	governor->setNormalSpellPoints(0);
	const auto improved = newHorizonsHeroes::dailySpellPointRecovery(*governor, true);
	map()->storeGovernorProjectRank(ProjectType::CISTERNS, town->id, 0);
	const auto ordinary = newHorizonsHeroes::dailySpellPointRecovery(*governor, true);
	EXPECT_EQ(improved.normal, std::min(governor->manaLimit(), ordinary.normal + 10));
	EXPECT_EQ(improved.bufferGain, ordinary.bufferGain);
	const auto incompleteDawn = newHorizonsHeroes::dailySpellPointRecovery(*governor, false);
	map()->storeGovernorProjectRank(ProjectType::CISTERNS, town->id, 5);
	EXPECT_EQ(newHorizonsHeroes::dailySpellPointRecovery(*governor, false).normal, incompleteDawn.normal);
	governor->setNormalSpellPoints(std::max(0, governor->manaLimit() - 3));
	const auto normal = governor->getNormalSpellPoints();
	EXPECT_EQ(newHorizonsHeroes::dailySpellPointRecovery(*governor, true).normal, governor->manaLimit());
	EXPECT_GE(newHorizonsHeroes::dailySpellPointRecovery(*governor, false).normal, normal);
	map()->getTile(position).terrainType = ETerrainId::GRASS;
	EXPECT_EQ(cisternManaRecovery(*governor), 0);
	ASSERT_NO_FATAL_FAILURE(camp(handler, {24, 24, 0}));
	map()->getTile({24, 24, 0}).terrainType = ETerrainId::SAND;
	EXPECT_EQ(cisternManaRecovery(*governor), 0);
}

TEST_F(GovernorTerrainEconomyTest, QuotesAdvanceIndependentRanksAndStopAtV)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto first = terrainProjectQuote(*town, ProjectType::PASTURES);
	ASSERT_TRUE(first);
	EXPECT_EQ(first->targetLevel, 1);
	EXPECT_EQ(first->nextCapacity, 6);
	EXPECT_EQ(first->dailyIncomeIncrease[GameResID::GOLD], 60);
	EXPECT_NE(first->effectDescription.find("Capacity 0 -> 6 tiles."), std::string::npos);
	EXPECT_NE(first->effectDescription.find("Pasture income before handicap 0 -> 60 Gold per day."), std::string::npos);
	map()->storeGovernorProjectRank(ProjectType::PASTURES, town->id, 4);
	const auto fifth = terrainProjectQuote(*town, ProjectType::PASTURES);
	ASSERT_TRUE(fifth);
	EXPECT_EQ(fifth->targetLevel, 5);
	EXPECT_EQ(fifth->nextCapacity, 40);
	EXPECT_EQ(fifth->dailyIncomeIncrease[GameResID::GOLD], 100);
	EXPECT_NE(fifth->effectDescription.find("Pasture income before handicap 300 -> 400 Gold per day."), std::string::npos);
	EXPECT_EQ(currentLevel(*town, ProjectType::CISTERNS), 0);
	map()->storeGovernorProjectRank(ProjectType::PASTURES, town->id, 5);
	EXPECT_FALSE(terrainProjectQuote(*town, ProjectType::PASTURES));
	const auto eligible = fertileTiles();
	ASSERT_GE(eligible.size(), 4u);
	map()->getTile(eligible[0]).terrainType = ETerrainId::SAND;
	for(size_t index = 1; index < 4; ++index)
		map()->getTile(eligible[index]).terrainType = ETerrainId::ROUGH;
	const auto cistern = terrainProjectQuote(*town, ProjectType::CISTERNS);
	ASSERT_TRUE(cistern);
	EXPECT_EQ(cistern->manaRecoveryIncrease, 2);
	EXPECT_EQ(cistern->nextCapacity, 2);
	EXPECT_NE(cistern->effectDescription.find("Cistern recovery 0 -> 2 normal mana per completed dawn"), std::string::npos);
	map()->storeGovernorProjectRank(ProjectType::STONE_QUARRY, town->id, 2);
	const auto quarry = terrainProjectQuote(*town, ProjectType::STONE_QUARRY);
	ASSERT_TRUE(quarry);
	EXPECT_EQ(quarry->eligibleTiles, 3);
	EXPECT_EQ(quarry->constructionOreDiscountIncrease, 1);
	EXPECT_EQ(quarry->nextCapacity, 3);
	EXPECT_NE(quarry->effectDescription.find("Construction and fortification discount 2 -> 3 Ore per order"), std::string::npos);
	map()->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(false));
	EXPECT_FALSE(terrainProjectQuote(*town, ProjectType::PASTURES));
	EXPECT_EQ(terrainDailyGold(*town), 0);
}


TEST_F(GovernorTerrainEconomyTest, IncomeSourcesSumExactlyThroughHandicapAndRegionalServicePauses)
{
	incomePercent = 67;
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), terrainOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	town->addBuilding(BuildingID::TOWN_HALL);
	town->addBuilding(BuildingID::CITY_HALL);
	const auto tiles = fertileTiles();
	ASSERT_GT(tiles.size(), 10u);
	bool shoreline = false;
	for(const auto & position : tiles)
	{
		map()->getTile(position).terrainType = ETerrainId::WATER;
		if(terrainEligibleTiles(*town, ProjectType::FISHERY) > 0)
		{
			shoreline = true;
			break;
		}
		map()->getTile(position).terrainType = ETerrainId::GRASS;
	}
	ASSERT_TRUE(shoreline);
	map()->storeGovernorProjectRank(ProjectType::PASTURES, town->id, 1);
	map()->storeGovernorProjectRank(ProjectType::FISHERY, town->id, 1);
	for(const auto [resource, value] : {std::pair{GameResID::WOOD, 3}, std::pair{GameResID::ORE, -2}})
		town->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::GENERATE_RESOURCE,
			BonusSource::OTHER, value, BonusSourceID(), BonusSubtypeID(GameResID(resource))));

	const auto breakdown = townIncomeBreakdown(*town);
	ResourceSet sum;
	ResourceSet beforeHandicap;
	std::map<TownIncomeSource, ResourceSet> sources;
	int halls = 0;
	for(const auto & row : breakdown.rows)
	{
		EXPECT_FALSE(row.amount.empty());
		sum += row.amount;
		sources[row.source] += row.amount;
		if(row.source != TownIncomeSource::HANDICAP)
			beforeHandicap += row.amount;
		if(row.source == TownIncomeSource::BUILDING
			&& (row.building == BuildingID::VILLAGE_HALL || row.building == BuildingID::TOWN_HALL || row.building == BuildingID::CITY_HALL))
		{
			EXPECT_EQ(row.building, BuildingID::CITY_HALL);
			++halls;
		}
	}
	EXPECT_EQ(halls, 1);
	EXPECT_EQ(sum, breakdown.total);
	EXPECT_EQ(sum, town->dailyIncome());
	auto expected = beforeHandicap;
	expected.applyHandicap(incomePercent);
	EXPECT_EQ(breakdown.total, expected);
	EXPECT_EQ(sources[TownIncomeSource::HANDICAP], expected - beforeHandicap);
	EXPECT_LT(sources[TownIncomeSource::HANDICAP][GameResID::GOLD], 0);
	EXPECT_EQ(sources[TownIncomeSource::TOWN_BONUS][GameResID::WOOD], 3);
	EXPECT_EQ(sources[TownIncomeSource::TOWN_BONUS][GameResID::ORE], -2);
	EXPECT_EQ(sources[TownIncomeSource::PASTURES][GameResID::GOLD], 60);
	EXPECT_EQ(sources[TownIncomeSource::FISHERY][GameResID::GOLD], 10);
	EXPECT_GT(sources[TownIncomeSource::GOVERNOR][GameResID::GOLD], 0);
	EXPECT_EQ(terrainDailyGold(*town), 70);

	ASSERT_NO_FATAL_FAILURE(camp(handler, {24, 24, 0}));
	const auto inactive = townIncomeBreakdown(*town);
	ResourceSet inactiveSum;
	for(const auto & row : inactive.rows)
	{
		EXPECT_NE(row.source, TownIncomeSource::GOVERNOR);
		EXPECT_NE(row.source, TownIncomeSource::PASTURES);
		EXPECT_NE(row.source, TownIncomeSource::FISHERY);
		inactiveSum += row.amount;
	}
	EXPECT_EQ(inactiveSum, inactive.total);
	EXPECT_EQ(inactive.total, town->dailyIncome());
	EXPECT_EQ(terrainDailyGold(*town), 0);

	handler.setOwner(town, PlayerColor::NEUTRAL);
	const auto neutral = townIncomeBreakdown(*town);
	ResourceSet neutralSum;
	for(const auto & row : neutral.rows)
	{
		EXPECT_TRUE(row.source == TownIncomeSource::BUILDING || row.source == TownIncomeSource::TOWN_BONUS);
		neutralSum += row.amount;
	}
	EXPECT_EQ(neutralSum, neutral.total);
	EXPECT_EQ(neutral.total, town->dailyIncome());
	EXPECT_EQ(neutral.total[GameResID::WOOD], 3);
	EXPECT_EQ(neutral.total[GameResID::ORE], -2);
}
