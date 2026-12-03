/*
 * CaravanRoutingTest.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"

#include "../mock/TinyMapGameTest.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/pathfinder/CaravanRouting.h"

namespace
{
const PlayerColor CARAVAN_ROUTING_OWNER(0);
const PlayerColor ENEMY(1);
constexpr int3 START{5, 5, 0};
constexpr int3 END{9, 5, 0};
constexpr int3 CHOKE{7, 5, 0};
constexpr int3 BYPASS{7, 6, 0};

class CaravanRoutingTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }

	void openCorridor(bool withGuard = false)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).name("Caravan routing")
			.playerActive(CARAVAN_ROUTING_OWNER).playerActive(ENEMY)
			.hero({17, 16, 0}, HeroTypeID(0), CARAVAN_ROUTING_OWNER)
			.hero({17, 18, 0}, HeroTypeID(1), ENEMY);
		if(withGuard)
			builder.monster(BYPASS, CreatureID(0), 12);
		startWithMap(std::move(builder));
		revealMap(CARAVAN_ROUTING_OWNER);
		for(int x = 0; x < map()->width; ++x)
			for(int y = 0; y < map()->height; ++y)
				map()->getTile({x, y, 0}).terrainType = ETerrainId::ROCK;
		setCorridorSurface(ETerrainId::GRASS, RoadId::NO_ROAD);
	}

	void setCorridorSurface(TerrainId terrain, RoadId road)
	{
		for(int x = START.x; x <= END.x; ++x)
		{
			auto & tile = map()->getTile({x, START.y, START.z});
			tile.terrainType = terrain;
			tile.roadType = road;
		}
	}

	std::optional<std::vector<CaravanRouteStep>> route(int dailyMovement = 1500) const
	{
		return findCaravanRoute(*gameState(), CARAVAN_ROUTING_OWNER, START, END, dailyMovement);
	}
};

int totalCost(const std::vector<CaravanRouteStep> & route)
{
	int result = 0;
	for(const auto & step : route)
		result += step.cost;
	return result;
}

TEST_F(CaravanRoutingTest, RoadsAndRoughGroundAffectDistanceAndTravelDays)
{
	openCorridor();
	const auto grass = route();
	ASSERT_TRUE(grass);
	ASSERT_EQ(grass->size(), 4);
	EXPECT_EQ(grass->front().position, START + int3(1, 0, 0));
	EXPECT_EQ(grass->back().position, END);
	EXPECT_EQ(estimateCaravanRouteDays(*grass, 300), 2);

	setCorridorSurface(ETerrainId::GRASS, RoadId::COBBLESTONE_ROAD);
	const auto roads = route();
	ASSERT_TRUE(roads);
	EXPECT_LT(totalCost(*roads), totalCost(*grass));
	EXPECT_EQ(estimateCaravanRouteDays(*roads, 300), 1);

	setCorridorSurface(ETerrainId::SWAMP, RoadId::NO_ROAD);
	const auto swamp = route();
	ASSERT_TRUE(swamp);
	EXPECT_GT(totalCost(*swamp), totalCost(*grass));
	EXPECT_EQ(estimateCaravanRouteDays(*swamp, 250), 4);
}

TEST_F(CaravanRoutingTest, UnexploredChokeBlocksRouteUntilRevealed)
{
	openCorridor();
	auto & fog = gameState()->getPlayerTeam(CARAVAN_ROUTING_OWNER)->fogOfWarMap;
	fog[CHOKE] = 0;
	EXPECT_FALSE(route());

	fog[CHOKE] = 1;
	EXPECT_TRUE(route());
}

TEST_F(CaravanRoutingTest, EnemyOccupationReroutesAroundChokeAndClearingItRestoresDirectPath)
{
	openCorridor();
	const auto direct = route();
	ASSERT_TRUE(direct);
	const auto * enemy = findHeroByOwner(ENEMY);
	ASSERT_NE(enemy, nullptr);
	const int3 originalPosition = enemy->anchorPos();
	map()->moveObject(enemy->id, enemy->convertFromVisitablePos(CHOKE));
	ASSERT_EQ(enemy->visitablePos(), CHOKE);
	EXPECT_FALSE(route());

	map()->getTile(BYPASS).terrainType = ETerrainId::GRASS;
	const auto detour = route();
	ASSERT_TRUE(detour);
	EXPECT_TRUE(std::ranges::any_of(*detour, [](const auto & step) { return step.position == BYPASS; }));
	EXPECT_GT(totalCost(*detour), totalCost(*direct));

	map()->moveObject(enemy->id, originalPosition);
	const auto reopened = route();
	ASSERT_TRUE(reopened);
	EXPECT_EQ(totalCost(*reopened), totalCost(*direct));
}

TEST_F(CaravanRoutingTest, ADefeatedNeutralGuardReopensThePassage)
{
	openCorridor(true);
	const auto * guard = findFirst<CGCreature>();
	ASSERT_NE(guard, nullptr);
	map()->getTile(guard->visitablePos()).terrainType = ETerrainId::GRASS;
	ASSERT_TRUE(map()->guardingCreaturePosition(CHOKE).isValid());
	EXPECT_FALSE(route());

	RemoveObject defeated(guard->id, CARAVAN_ROUTING_OWNER);
	gameState()->apply(defeated);
	EXPECT_TRUE(route());
}

TEST(CaravanTravelDaysTest, WholeStepsConsumeSeparateDailyAllowances)
{
	const std::vector<CaravanRouteStep> route{{{1, 0, 0}, 60}, {{2, 0, 0}, 60}, {{3, 0, 0}, 60}};
	EXPECT_EQ(estimateCaravanRouteDays(route, 100), 3);
	EXPECT_EQ(estimateCaravanRouteDays(route, 120), 2);
	EXPECT_EQ(estimateCaravanRouteDays({}, 100), 0);
}
}
