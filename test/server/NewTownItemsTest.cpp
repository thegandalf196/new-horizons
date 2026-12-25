/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsEstatesFixture.h"
#include "../../lib/mapObjects/ItemDay.h"
#include "../../lib/rewardable/Reward.h"
#include "../../server/ItemVisits.h"

// The new artifacts that lower prices in towns.
namespace estatesTest
{
class NewTownItemsTest : public estatesTest::Fixture
{
protected:
	static ArtifactID item(const char * id) { return ArtifactID(ArtifactID::decode(id)); }

	static int gold(const ResourceSet & cost) { return cost[EGameResID::GOLD]; }
};

TEST_F(NewTownItemsTest, QuillLowersTheCostWhereTheHeroStands)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const BuildingID building(BuildingID::TOWN_HALL);
	const auto base = town->getBuildingCost(building);
	newHorizonsItemDay::beginDay(*first);
	town->setVisitingHero(first);
	ASSERT_TRUE(handler.giveHeroNewArtifact(first, item("new-horizons:quillOfEdicts"), ArtifactPosition::RIGHT_HAND));
	EXPECT_EQ(town->getBuildingCost(building), base) << "put on today, it helps tomorrow";
	newHorizonsItemDay::beginDay(*first);
	const auto reduced = town->getBuildingCost(building);
	EXPECT_EQ(gold(reduced), (gold(base) * 90 + 99) / 100);
	EXPECT_EQ(reduced[EGameResID::GEMS], base[EGameResID::GEMS]);
	town->setVisitingHero(nullptr);
	EXPECT_EQ(town->getBuildingCost(building), base);
}

TEST_F(NewTownItemsTest, ScalesLowerTheGoldForCreatures)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto recruit = creature("core:griffin");
	town->creatures = {{100, {recruit}}};
	const auto base = town->getTotalRecruitmentCost(recruit, 10, first);
	ASSERT_TRUE(handler.giveHeroNewArtifact(first, item("new-horizons:honestScales"), ArtifactPosition::LEFT_HAND));
	newHorizonsItemDay::beginDay(*first);
	const auto reduced = town->getTotalRecruitmentCost(recruit, 10, first);
	EXPECT_EQ(gold(reduced), gold(base) - gold(base) * 5 / 100);
	EXPECT_EQ(town->getRecruitmentAmount(recruit, reduced, 100, first), 10);
	EXPECT_EQ(town->getTotalRecruitmentCost(recruit, 10, second), base);
}

TEST_F(NewTownItemsTest, TownsPayTheRegentOnceAWeek)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto treasury = [this] { return gameState()->getPlayerState(PLAYER)->resources[EGameResID::GOLD]; };
	ASSERT_TRUE(handler.giveHeroNewArtifact(first, item("new-horizons:ermineCape"), ArtifactPosition::SHOULDERS));
	const auto before = treasury();
	itemVisits::townPays(handler, *town, *first);
	EXPECT_EQ(treasury(), before) << "put on today, it helps tomorrow";
	newHorizonsItemDay::beginDay(*first);
	itemVisits::townPays(handler, *town, *first);
	EXPECT_EQ(treasury(), before + 500);
	itemVisits::townPays(handler, *town, *first);
	EXPECT_EQ(treasury(), before + 500);
}

TEST_F(NewTownItemsTest, WhiteRoadRefreshesOnceADay)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	ASSERT_TRUE(handler.giveHeroNewArtifact(first, item("new-horizons:mantleOfTheWhiteRoad"), ArtifactPosition::SHOULDERS));
	newHorizonsItemDay::beginDay(*first);
	const int start = first->movementPointsLimit() - 40;
	handler.setMovePoints(first->id, start);
	itemVisits::refreshOnTheRoad(handler, *mine, *first);
	EXPECT_EQ(first->movementPointsRemaining(), start);
	itemVisits::refreshOnTheRoad(handler, *town, *first);
	EXPECT_EQ(first->movementPointsRemaining(), start + 25);
	itemVisits::refreshOnTheRoad(handler, *town, *first);
	EXPECT_EQ(first->movementPointsRemaining(), start + 25);
}

TEST_F(NewTownItemsTest, EmptyTownsPayAndTheToadTrades)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	town->setVisitingHero(nullptr);
	const auto income = gold(town->dailyIncome());
	const auto markets = town->getMarketEfficiency();
	ASSERT_TRUE(handler.giveHeroNewArtifact(first, item("new-horizons:sealOfTheEmptyChair"), ArtifactPosition::RIGHT_RING));
	ASSERT_TRUE(handler.giveHeroNewArtifact(first, item("new-horizons:jadeToad"), ArtifactPosition::MISC1));
	EXPECT_EQ(gold(town->dailyIncome()), income + 150);
	if(markets > 0)
	{
		EXPECT_EQ(town->getMarketEfficiency(), markets + 1);
	}
	town->setVisitingHero(first);
	EXPECT_EQ(gold(town->dailyIncome()), income);
	town->setVisitingHero(nullptr);
}

TEST_F(NewTownItemsTest, KeyOpensTheLastChest)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	Rewardable::Reward reward;
	reward.resources[EGameResID::GOLD] = 1000;
	const auto found = [&](Obj place) { return gold(reward.visitResources(first, place)); };
	const auto guarded = found(Obj::CRYPT);
	const auto open = found(Obj::WINDMILL);
	ASSERT_TRUE(handler.giveHeroNewArtifact(first, item("new-horizons:jailersKey"), ArtifactPosition::NECK));
	EXPECT_EQ(found(Obj::CRYPT), guarded + 250);
	EXPECT_EQ(found(Obj::WINDMILL), open);
}
}
