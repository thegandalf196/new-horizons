/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorLandUse.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/GovernorProjectPacks.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
using namespace newHorizonsGovernors;
const PlayerColor landOwner(0);
const PlayerColor landOpponent(1);

class GovernorLandUseTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
	const CreatureID skeleton{CreatureID::decode("core:skeleton")};
	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		JsonNode rules;
		rules["projectTrackVersion"].Integer() = 2;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}

	void startGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(landOwner).playerActive(landOpponent)
			.town({10, 10, 0}, FactionID::NECROPOLIS, landOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, landOpponent).townGarrison({})
			.hero({24, 24, 0}, HeroTypeID(HeroTypeID::decode("core:isra")), landOwner).heroGarrison({{skeleton, 1}})
			.hero({29, 29, 0}, HeroTypeID(0), landOpponent).heroGarrison({{skeleton, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({10, 10, 0});
		governor = findHeroAt({24, 24, 0});
		ASSERT_TRUE(town && governor);
		if(!town->hasBuilt(BuildingID::DWELL_LVL_1))
			town->addBuilding(BuildingID::DWELL_LVL_1);
		revealMap(landOwner);
	}

	void appoint(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(landOwner);
		handler.turnOrder->addPlayer(landOpponent);
		handler.turnOrder->onGameStarted();
		handler.changeObjPos(governor->id, town->visitablePos(), landOwner);
		town->setVisitingHero(governor);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, landOwner));
		grantResources(landOwner, EGameResID::GOLD, 50000);
		grantResources(landOwner, EGameResID::SULFUR, 10);
	}

	std::vector<int3> leaveFertileTiles(size_t count)
	{
		auto fertile = eligibleGovernorLandTiles(*town, ProjectType::SALT_THE_EARTH);
		if(fertile.size() < count)
			return {};
		for(size_t index = count; index < fertile.size(); ++index)
			map()->getTile(fertile[index]).terrainType = ETerrainId::DIRT;
		fertile.resize(count);
		return fertile;
	}
};
}

TEST_F(GovernorLandUseTest, PinnedSaltOrderChargesOncePausesOutsideAndReloads)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), landOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto fertile = leaveFertileTiles(6);
	ASSERT_EQ(fertile.size(), 6u);
	map()->storeGovernorProjectRank(ProjectType::PASTURES, town->id, 1);
	map()->storeGovernorProjectRank(ProjectType::SALTING_PROGRAM, town->id, 1);
	const auto selected = fertile.front();
	const std::vector<int3> tiles{selected};
	const auto type = ProjectType::SALT_THE_EARTH;
	const auto quote = projectQuote(*town, type, town->id, SpellID::NONE, tiles);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->dailyIncomeIncrease[EGameResID::GOLD], -10);
	ASSERT_EQ(quote->weeklyGrowthIncrease.size(), 1u);
	EXPECT_EQ(quote->weeklyGrowthIncrease.front().second, 1);
	EXPECT_FALSE(projectQuote(*town, type, town->id, SpellID::NONE, {selected, selected}));
	EXPECT_FALSE(projectQuote(*town, type, town->id, SpellID::NONE, {{0, 0, 0}}));
	const auto resources = gameState()->getPlayerState(landOwner)->resources;
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, type, town->id, SpellID::NONE, landOwner, tiles));
	EXPECT_EQ(gameState()->getPlayerState(landOwner)->resources, resources - quote->cost);
	EXPECT_EQ(map()->governorProject(town->id).targetTiles, tiles);
	EXPECT_FALSE(handler.commissionGovernorProject(town->id, type, town->id, SpellID::NONE, landOwner, tiles));
	EXPECT_EQ(gameState()->getPlayerState(landOwner)->resources, resources - quote->cost);

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored->getMap().governorProject(town->id), map()->governorProject(town->id));
	town->setVisitingHero(nullptr);
	handler.changeObjPos(governor->id, {24, 24, 0}, landOwner);
	const auto previous = map()->governorProject(town->id);
	handler.onNewTurn();
	EXPECT_EQ(map()->governorProject(town->id), previous);
	handler.changeObjPos(governor->id, fertile.back(), landOwner);
	ASSERT_TRUE(canWorkOnProject(*town));
	for(int day = 0; day < 4 && !map()->governorProject(town->id).empty(); ++day)
		handler.onNewTurn();
	EXPECT_TRUE(map()->governorProject(town->id).empty());
	EXPECT_EQ(map()->governorSaltedGround(selected), town->id);
	EXPECT_EQ(map()->getTile(selected).getTerrainID(), ETerrainId::GRASS);
	EXPECT_EQ(map()->governorSaltedTileCount(town->id), 1);
	EXPECT_FALSE(projectQuote(*town, type, town->id, SpellID::NONE, tiles));
	EXPECT_TRUE(projectQuote(*town, type, town->id, SpellID::NONE, {fertile.at(1)}));
	EXPECT_EQ(pastureDailyGold(*town, 1), 50);
	auto completed = std::make_shared<CGameState>();
	completed->preInit(LIBRARY);
	completed->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(completed->getMap().governorSaltedGround(selected), town->id);
}

TEST_F(GovernorLandUseTest, RankFiveKeepsRepeatOrdersAndReclamationReversesActualYield)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto fertile = leaveFertileTiles(6);
	ASSERT_EQ(fertile.size(), 6u);
	map()->storeGovernorProjectRank(ProjectType::PASTURES, town->id, 1);
	map()->storeGovernorProjectRank(ProjectType::SALTING_PROGRAM, town->id, 5);
	map()->storeGovernorProjectRank(ProjectType::RECLAMATION_PROGRAM, town->id, 5);
	EXPECT_FALSE(projectQuote(*town, ProjectType::SALTING_PROGRAM, town->id));
	EXPECT_FALSE(projectQuote(*town, ProjectType::RECLAMATION_PROGRAM, town->id));
	std::vector<int3> tiles(fertile.begin(), fertile.begin() + 5);
	std::ranges::sort(tiles);
	ASSERT_TRUE(landProjectQuote(*town, ProjectType::SALT_THE_EARTH, tiles));
	map()->applyGovernorLandUse(town->id, tiles, true);
	ASSERT_THROW(map()->applyGovernorLandUse(town->id, {fertile.back(), tiles.front()}, true), std::runtime_error);
	EXPECT_FALSE(isSaltedGround(*town, fertile.back()));
	const auto quote = landProjectQuote(*town, ProjectType::LAND_RECLAMATION, tiles);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->dailyIncomeIncrease[EGameResID::GOLD], 50);
	ASSERT_EQ(quote->weeklyGrowthIncrease.size(), 1u);
	EXPECT_EQ(quote->weeklyGrowthIncrease.front().second, -5);
	map()->applyGovernorLandUse(town->id, tiles, false);
	EXPECT_EQ(pastureDailyGold(*town, 1), 60);
	EXPECT_EQ(map()->governorSaltedTileCount(town->id), 0);
	EXPECT_TRUE(landProjectQuote(*town, ProjectType::SALT_THE_EARTH, tiles));
}

TEST_F(GovernorLandUseTest, AutomaticOrdersChooseNearestEligibleTilesAndExcludeInvalidGround)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto fertile = leaveFertileTiles(8);
	ASSERT_EQ(fertile.size(), 8u);
	map()->getTile(fertile.at(0)).roadType = RoadId::DIRT_ROAD;
	map()->getTile(fertile.at(1)).terrainType = ETerrainId::DIRT;
	map()->applyGovernorLandUse(town->id, {fertile.at(2)}, true);
	map()->storeGovernorProjectRank(ProjectType::SALTING_PROGRAM, town->id, 2);
	const auto eligible = eligibleGovernorLandTiles(*town, ProjectType::SALT_THE_EARTH);
	ASSERT_EQ(eligible.size(), 5u);
	std::vector<int3> expected(eligible.begin(), eligible.begin() + 2);
	std::ranges::sort(expected);
	const auto selected = automaticGovernorLandTiles(*town, ProjectType::SALT_THE_EARTH);
	EXPECT_EQ(selected, expected);
	for(const auto & tile : selected)
	{
		EXPECT_NE(tile, fertile.at(0));
		EXPECT_NE(tile, fertile.at(1));
		EXPECT_NE(tile, fertile.at(2));
	}
	const auto automatic = landProjectQuote(*town, ProjectType::SALT_THE_EARTH, {});
	const auto explicitQuote = landProjectQuote(*town, ProjectType::SALT_THE_EARTH, expected);
	ASSERT_TRUE(automatic && explicitQuote);
	EXPECT_EQ(automatic->cost, explicitQuote->cost);
	EXPECT_EQ(automatic->requiredWork, explicitQuote->requiredWork);
	EXPECT_EQ(automatic->eligibleTiles, 2);
	EXPECT_TRUE(automaticGovernorLandTiles(*town, ProjectType::JURISDICTION).empty());
	EXPECT_TRUE(projectQuote(*town, ProjectType::JURISDICTION, town->id));
	map()->storeGovernorProjectRank(ProjectType::SALTING_PROGRAM, town->id, 0);
	EXPECT_TRUE(automaticGovernorLandTiles(*town, ProjectType::SALT_THE_EARTH).empty());
	EXPECT_FALSE(landProjectQuote(*town, ProjectType::SALT_THE_EARTH, {}));
}

TEST_F(GovernorLandUseTest, EmptyCommissionPinsPaidBatchThroughReloadAndAutomaticallyReclaims)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), landOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	ASSERT_EQ(leaveFertileTiles(6).size(), 6u);
	map()->storeGovernorProjectRank(ProjectType::SALTING_PROGRAM, town->id, 2);
	map()->storeGovernorProjectRank(ProjectType::RECLAMATION_PROGRAM, town->id, 2);
	const auto selected = automaticGovernorLandTiles(*town, ProjectType::SALT_THE_EARTH);
	ASSERT_EQ(selected.size(), 2u);
	const auto quote = projectQuote(*town, ProjectType::SALT_THE_EARTH, town->id);
	ASSERT_TRUE(quote);
	const auto resources = gameState()->getPlayerState(landOwner)->resources;
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::SALT_THE_EARTH, town->id, SpellID::NONE, landOwner));
	const auto pinned = map()->governorProject(town->id);
	EXPECT_EQ(pinned.targetTiles, selected);
	EXPECT_EQ(pinned.paidCost, quote->cost);
	EXPECT_EQ(gameState()->getPlayerState(landOwner)->resources, resources - quote->cost);
	EXPECT_FALSE(handler.commissionGovernorProject(town->id, ProjectType::SALT_THE_EARTH, town->id, SpellID::NONE, landOwner));
	EXPECT_EQ(gameState()->getPlayerState(landOwner)->resources, resources - quote->cost);

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored->getMap().governorProject(town->id), pinned);
	GameHandlerTestServer restoredServer(restored, landOwner);
	CGameHandler restoredHandler(restoredServer, restored);
	for(int day = 0; day < 5 && !restored->getMap().governorProject(town->id).empty(); ++day)
		restoredHandler.onNewTurn();
	ASSERT_TRUE(restored->getMap().governorProject(town->id).empty());
	for(const auto & tile : selected)
	{
		EXPECT_EQ(restored->getMap().governorSaltedGround(tile), town->id);
		EXPECT_EQ(restored->getMap().getTile(tile).getTerrainID(), ETerrainId::GRASS);
	}
	restoredHandler.turnOrder->addPlayer(landOwner);
	restoredHandler.turnOrder->addPlayer(landOpponent);
	restoredHandler.turnOrder->onGameStarted();
	ASSERT_TRUE(restoredHandler.turnOrder->isPlayerMakingTurn(landOwner));
	const auto * restoredTown = restored->getTown(town->id);
	const auto reclaim = projectQuote(*restoredTown, ProjectType::LAND_RECLAMATION, town->id);
	ASSERT_TRUE(reclaim);
	const auto beforeReclaim = restored->getPlayerState(landOwner)->resources;
	ASSERT_TRUE(restoredHandler.commissionGovernorProject(town->id, ProjectType::LAND_RECLAMATION, town->id, SpellID::NONE, landOwner));
	EXPECT_EQ(restored->getMap().governorProject(town->id).targetTiles, selected);
	EXPECT_EQ(restored->getPlayerState(landOwner)->resources, beforeReclaim - reclaim->cost);
	for(int day = 0; day < 5 && !restored->getMap().governorProject(town->id).empty(); ++day)
		restoredHandler.onNewTurn();
	EXPECT_TRUE(restored->getMap().governorProject(town->id).empty());
	EXPECT_EQ(restored->getMap().governorSaltedTileCount(town->id), 0);
	EXPECT_FALSE(projectQuote(*restoredTown, ProjectType::LAND_RECLAMATION, town->id));
}
