/*
 * SightWatchTest.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "../mock/TinyMapGameTest.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"

namespace
{
const PlayerColor SIGHT_RED(0);
const PlayerColor SIGHT_BLUE(1);
}

class SightWatchTest : public TinyMapGameTest
{
protected:
	void begin(SightWatch::Stage stage = SightWatch::Stage::COUNT)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(72, true)
			.playerActive(SIGHT_RED).playerActive(SIGHT_BLUE)
			.randomTown({12, 12, 0}, SIGHT_RED).randomTown({60, 60, 0}, SIGHT_BLUE)
			.hero({30, 30, 0}, HeroTypeID(0), SIGHT_RED).hero({40, 55, 0}, HeroTypeID(20), SIGHT_BLUE)
			.mine({50, 20, 0}, MapObjectSubID(0), SIGHT_RED);
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		watch().start(*gameState(), stage);
		expectExactCounts("start");
	}

	SightWatch & watch() const { return gameState()->sightWatch; }
	TeamID team(PlayerColor player) const { return gameState()->players.at(player).team; }

	/// Counts every tile from the distance rule alone, then compares with a full rebuild.
	void expectExactCounts(const std::string & when)
	{
		for(const auto & [id, state] : gameState()->teams)
		{
			std::vector<const CGObjectInstance *> watching;
			for(const auto & player : gameState()->players)
				if(player.second.team == id)
					for(const auto * object : player.second.getOwnedObjects())
						watching.push_back(object);

			int wrong = 0;
			for(int z = 0; z < map()->levels(); ++z)
				for(int x = 0; x < map()->width; ++x)
					for(int y = 0; y < map()->height; ++y)
					{
						const int3 tile(x, y, z);
						const auto expected = std::ranges::count_if(watching, [&tile](const auto * object)
						{
							const auto center = object->getSightCenter();
							return center.z == tile.z && static_cast<int>(center.dist(tile, int3::DIST_2D)) <= SightWatch::watchRadius(*object);
						});
						wrong += watch().watchers(id, tile) != expected;
					}
			EXPECT_EQ(wrong, 0) << when << ", team " << id.getNum();
		}
		EXPECT_EQ(watch().rebuild(*gameState()), 0) << when;
	}

	void move(CGHeroInstance & hero, const int3 & anchor, TryMoveHero::EResult result)
	{
		TryMoveHero pack;
		pack.id = hero.id;
		pack.start = hero.anchorPos();
		pack.end = anchor;
		pack.movePoints = hero.movementPointsRemaining();
		pack.result = result;
		gameState()->apply(pack);
		ASSERT_EQ(hero.anchorPos(), anchor);
	}

	void setOwner(const CGObjectInstance & object, PlayerColor owner)
	{
		SetObjectProperty pack;
		pack.id = object.id;
		pack.what = ObjProperty::OWNER;
		pack.identifier = ObjPropertyID(owner);
		gameState()->apply(pack);
	}
};

TEST_F(SightWatchTest, StepsAndTeleportsFollowTheHero)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * hero = findHeroByOwner(SIGHT_RED);
	const auto start = hero->anchorPos();
	int step = 0;
	for(const int3 & way : {int3(1, 0, 0), int3(1, 1, 0), int3(0, 1, 0), int3(-1, 1, 0), int3(-1, -1, 0)})
	{
		ASSERT_NO_FATAL_FAILURE(move(*hero, hero->anchorPos() + way, TryMoveHero::SUCCESS));
		expectExactCounts("step " + std::to_string(++step));
	}

	ASSERT_NO_FATAL_FAILURE(move(*hero, {3, 70, 0}, TryMoveHero::TELEPORTATION));
	expectExactCounts("teleport to the map edge");
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), start), 0);

	ASSERT_NO_FATAL_FAILURE(move(*hero, {30, 30, 1}, TryMoveHero::TELEPORTATION));
	expectExactCounts("teleport underground");
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), hero->visitablePos()), 1);
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), int3(hero->visitablePos().x, hero->visitablePos().y, 0)), 0);
}

TEST_F(SightWatchTest, OwnersAndRemovalFollow)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * mine = findObjectAt({50, 20, 0});
	ASSERT_NE(mine, nullptr);
	const auto place = mine->visitablePos();
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), place), 1);

	setOwner(*mine, SIGHT_BLUE);
	expectExactCounts("captured mine");
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), place), 0);
	EXPECT_EQ(watch().watchers(team(SIGHT_BLUE), place), 1);

	setOwner(*mine, PlayerColor::NEUTRAL);
	expectExactCounts("abandoned mine");
	EXPECT_EQ(watch().watchers(team(SIGHT_BLUE), place), 0);

	RemoveObject pack(findHeroByOwner(SIGHT_RED)->id, SIGHT_BLUE);
	gameState()->apply(pack);
	expectExactCounts("beaten hero");
}

TEST_F(SightWatchTest, SightBonusesFollow)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * hero = findHeroByOwner(SIGHT_RED);
	const int before = hero->getSightRadius();
	for(const int change : {4, -6})
	{
		GiveBonus pack(GiveBonus::ETarget::OBJECT);
		pack.id = hero->id;
		pack.bonus = Bonus(BonusDuration::ONE_DAY, BonusType::SIGHT_RADIUS, BonusSource::OTHER, change, BonusSourceID());
		gameState()->apply(pack);
		expectExactCounts("sight bonus " + std::to_string(change));
	}
	EXPECT_NE(hero->getSightRadius(), before);

	NewTurn day;
	day.day = gameState()->day + 1;
	gameState()->apply(day);
	EXPECT_EQ(hero->getSightRadius(), before);
	expectExactCounts("the bonuses ran out");
}

TEST_F(SightWatchTest, TownsWatchFurtherWithBetterWalls)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * town = gameState()->players.at(SIGHT_RED).getTowns().front();
	const auto rebuildAs = [&](std::set<BuildingID> walls)
	{
		RazeStructures raze;
		raze.tid = town->id;
		for(const auto wall : {BuildingID::FORT, BuildingID::CITADEL, BuildingID::CASTLE})
			if(town->hasBuilt(wall))
				raze.bid.insert(wall);
		gameState()->apply(raze);
		NewStructures build;
		build.tid = town->id;
		build.bid = std::move(walls);
		gameState()->apply(build);
		expectExactCounts("walls");
		return SightWatch::watchRadius(*town);
	};
	const int village = rebuildAs({});
	const int fort = rebuildAs({BuildingID::FORT});
	const int citadel = rebuildAs({BuildingID::FORT, BuildingID::CITADEL});
	const int castle = rebuildAs({BuildingID::FORT, BuildingID::CITADEL, BuildingID::CASTLE});
	EXPECT_LT(town->getSightRadius(), village);
	EXPECT_LT(village, fort);
	EXPECT_LT(fort, citadel);
	EXPECT_LT(citadel, castle);
}

TEST_F(SightWatchTest, OnlyExploredLandIsSeen)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto red = team(SIGHT_RED);
	const int3 far = gameState()->players.at(SIGHT_RED).getTowns().front()->visitablePos() + int3(6, 0, 0);
	ASSERT_GT(watch().watchers(red, far), 0);
	EXPECT_FALSE(watch().isSeenNow(*gameState(), red, far));
	revealMap(SIGHT_RED);
	EXPECT_TRUE(watch().isSeenNow(*gameState(), red, far));
	EXPECT_FALSE(watch().isSeenNow(*gameState(), red, {30, 30, 1}));
	EXPECT_FALSE(watch().isSeenNow(*gameState(), red, {-1, 0, 0}));

	watch().start(*gameState(), SightWatch::Stage::OFF);
	EXPECT_TRUE(watch().isSeenNow(*gameState(), red, {30, 30, 1})) << "without the watch explored land is seen";
}

TEST_F(SightWatchTest, AlliesShareTheirSight)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto red = team(SIGHT_RED);
	gameState()->teams.at(team(SIGHT_BLUE)).players.clear();
	gameState()->teams.at(red).players.insert(SIGHT_BLUE);
	gameState()->players.at(SIGHT_BLUE).team = red;
	watch().start(*gameState(), SightWatch::Stage::CONCEAL);
	expectExactCounts("alliance");

	auto * ally = findHeroByOwner(SIGHT_BLUE);
	ASSERT_NO_FATAL_FAILURE(move(*ally, findHeroByOwner(SIGHT_RED)->anchorPos() + int3(1, 0, 0), TryMoveHero::TELEPORTATION));
	expectExactCounts("allied heroes side by side");
	EXPECT_EQ(watch().watchers(red, ally->visitablePos()), 2);
	revealMap(SIGHT_RED);
	EXPECT_TRUE(makeCallback(SIGHT_RED)->isVisible(ally));
}

TEST_F(SightWatchTest, OnlyTheLastStageHidesAHeroOutOfSight)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	revealMap(SIGHT_RED);
	const auto red = makeCallback(SIGHT_RED);
	const auto blue = makeCallback(SIGHT_BLUE);
	auto * enemy = findHeroByOwner(SIGHT_BLUE);
	const auto listed = [&]() { return vstd::contains(red->getAllVisitableObjs(), static_cast<const CGObjectInstance *>(enemy)); };
	EXPECT_TRUE(listed());

	watch().start(*gameState(), SightWatch::Stage::CONCEAL);
	EXPECT_FALSE(listed());
	EXPECT_EQ(red->getObj(enemy->id, false), nullptr);
	EXPECT_TRUE(red->getVisitableObjs(enemy->visitablePos()).empty());
	EXPECT_TRUE(red->getBlockingObjs(enemy->visitablePos()).empty());
	EXPECT_TRUE(red->getFlaggableObjects(enemy->visitablePos()).empty());
	EXPECT_TRUE(red->getHeroes(SIGHT_BLUE).empty());
	EXPECT_TRUE(blue->isVisible(enemy));
	EXPECT_NE(red->getObj(gameState()->players.at(SIGHT_BLUE).getTowns().front()->id, false), nullptr) << "towns stay known";

	ASSERT_NO_FATAL_FAILURE(move(*enemy, findHeroByOwner(SIGHT_RED)->anchorPos() + int3(4, 0, 0), TryMoveHero::TELEPORTATION));
	EXPECT_TRUE(listed());
	EXPECT_NE(red->getObj(enemy->id, false), nullptr);
}

TEST_F(SightWatchTest, AMissedChangeIsFoundAndRepaired)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	// Moves the mine without a pack, which is what a forgotten hook looks like.
	findObjectAt({50, 20, 0})->setAnchorPos({55, 25, 0});
	EXPECT_GT(watch().rebuild(*gameState()), 0);
	EXPECT_EQ(watch().rebuild(*gameState()), 0);
}

TEST_F(SightWatchTest, ALoadedGameBuildsTheCountsAgain)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto red = team(SIGHT_RED);
	const auto place = findHeroByOwner(SIGHT_RED)->visitablePos();
	const auto setStage = [](int stage)
	{
		Settings stored = settings.write["newHorizons"]["sightWatchStage"];
		stored->Integer() = stage;
	};
	setStage(1);
	EXPECT_EQ(SightWatch::configuredStage(), SightWatch::Stage::COUNT);
	const auto saved = gameState()->saveToMemory();
	watch().start(*gameState(), SightWatch::Stage::OFF);
	EXPECT_TRUE(saved == gameState()->saveToMemory()) << "the counts are not saved";
	EXPECT_EQ(watch().watchers(red, place), 0);
	gameState()->loadFromMemory(saved);
	EXPECT_EQ(watch().watchers(red, place), 1);
	EXPECT_EQ(watch().rebuild(*gameState()), 0);
	setStage(0);
	gameState()->loadFromMemory(saved);
	EXPECT_FALSE(watch().active());
}
