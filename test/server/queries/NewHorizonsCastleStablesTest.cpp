/*
 * NewHorizonsCastleStablesTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "../../mock/GameHandlerTestServer.h"
#include "../../mock/TinyH3MBuilder.h"
#include "../../mock/TinyMapGameTest.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusCustomTypes.h"
#include "../../../lib/bonuses/BonusEnum.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/bonuses/BonusSelector.h"
#include "../../../lib/bonuses/CBonusSystemNode.h"
#include "../../../lib/entities/building/CBuilding.h"
#include "../../../lib/entities/faction/CTown.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapObjects/TownBuildingInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/pathfinder/TurnInfo.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/bonuses/Limiters.h"
#include "../../../lib/bonuses/Propagators.h"
#include "../../../lib/bonuses/Updaters.h"
#include "../../../server/CGameHandler.h"

#include <vector>

namespace
{
BonusSourceID stablesSource(const CGTownInstance & town)
{
	const auto & building = town.getTown()->buildings.at(BuildingID::SPECIAL_2);
	return BonusSourceID(building->getUniqueTypeID());
}

std::vector<const Bonus *> stablesBonuses(const CGHeroInstance & hero, const BonusSourceID & source)
{
	std::vector<const Bonus *> result;
	const auto bonuses = hero.getBonuses(Selector::source(BonusSource::TOWN_STRUCTURE, source)
		.And(Selector::typeSubtype(BonusType::MOVEMENT, BonusCustomSubtype::heroMovementLand)));
	for(const auto & bonus : *bonuses)
	{
		if(bonus)
			result.push_back(bonus.get());
	}
	return result;
}

class NewHorizonsCastleStablesTest : public TinyMapGameTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
	}

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void configurePlayer(PlayerSettings & settings) const override
	{
		if(settings.color == PlayerColor(0))
			settings.connectedPlayerIDs.clear();
	}
};
}

// Owner decision 2026-12-07: a visit grants +20% maximum land Movement on
// every day until the end of the week, including the visit day.
TEST_F(NewHorizonsCastleStablesTest, VisitGrantsTwentyPercentLandMovementUntilTheEndOfTheWeek)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).name("NewHorizonsCastleStables")
		.playerActive(PlayerColor(0))
		.playerActive(PlayerColor(1))
		.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0)).heroGarrison({{pikeman, 1}})
		.hero({9, 5, 0}, HeroTypeID(2), PlayerColor(0)).heroGarrison({{pikeman, 1}})
		.town({18, 18, 0}, FactionID::CASTLE, PlayerColor(0)).townGarrison({});
	startWithMap(std::move(builder));

	auto * town = expectAt<CGTownInstance>({18, 18, 0});
	auto * visitor = findHeroAt({5, 5, 0});
	auto * outsider = findHeroAt({9, 5, 0});
	ASSERT_TRUE(town && visitor && outsider);
	ASSERT_TRUE(visitor->usesNewHorizonsMovement());
	EXPECT_EQ(visitor->movementPointsLimit(), 200);

	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler gameHandler(server, gameState());
	gameHandler.randomizer->setSeed(201);
	ASSERT_TRUE(gameHandler.buildStructure(town->id, BuildingID::SPECIAL_2, true));
	ASSERT_TRUE(town->rewardableBuildings.contains(BuildingID::SPECIAL_2));
	const auto source = stablesSource(*town);
	gameHandler.onNewTurn();
	ASSERT_EQ(gameState()->day, 1);
	ASSERT_EQ(gameState()->getCalendar().getDayOfWeek(), 1);

	// Merely starting the day in town no longer grants anything.
	town->setVisitingHero(visitor);
	gameHandler.onNewTurn();
	ASSERT_EQ(gameState()->day, 2);
	EXPECT_TRUE(stablesBonuses(*visitor, source).empty());
	EXPECT_EQ(visitor->movementPointsLimit(), 200);

	// A visit raises the limit and today's remaining Movement by 20%.
	gameHandler.setMovePoints(visitor->id, 150);
	gameHandler.heroVisitCastle(town, visitor);
	auto bonuses = stablesBonuses(*visitor, source);
	ASSERT_EQ(bonuses.size(), 1u);
	EXPECT_EQ(bonuses.front()->val, 20);
	EXPECT_EQ(bonuses.front()->valType, BonusValueType::PERCENT_TO_BASE);
	EXPECT_EQ(bonuses.front()->duration, BonusDuration::ONE_WEEK);
	EXPECT_EQ(visitor->movementPointsLimit(), 240);
	EXPECT_EQ(visitor->movementPointsRemaining(), 190);
	EXPECT_TRUE(town->rewardableBuildings.at(BuildingID::SPECIAL_2)->wasVisited(visitor));
	EXPECT_TRUE(stablesBonuses(*outsider, source).empty());

	// A repeat visit in the same week neither stacks nor refills.
	gameHandler.heroVisitCastle(town, visitor);
	EXPECT_EQ(stablesBonuses(*visitor, source).size(), 1u);
	EXPECT_EQ(visitor->movementPointsLimit(), 240);
	EXPECT_EQ(visitor->movementPointsRemaining(), 190);
	town->setVisitingHero(nullptr);

	// The bonus survives a save and every remaining day of the week, away from town.
	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	ASSERT_NE(restored.getHero(visitor->id), nullptr);
	EXPECT_EQ(restored.getHero(visitor->id)->movementPointsLimit(), 240);
	while(gameState()->getCalendar().getDayOfWeek() != 7)
	{
		gameHandler.onNewTurn();
		EXPECT_EQ(visitor->movementPointsLimit(), 240) << "day " << gameState()->day;
		EXPECT_EQ(visitor->movementPointsRemaining(), 240) << "day " << gameState()->day;
	}

	// The new week starts with the ordinary pool.
	gameHandler.onNewTurn();
	ASSERT_EQ(gameState()->getCalendar().getDayOfWeek(), 1);
	EXPECT_TRUE(stablesBonuses(*visitor, source).empty());
	EXPECT_EQ(visitor->movementPointsLimit(), 200);
	EXPECT_EQ(visitor->movementPointsRemaining(), 200);
}
