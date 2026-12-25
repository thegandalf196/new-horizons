/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsEstatesFixture.h"
#include "../../lib/mapObjects/ItemDay.h"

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
}
