/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "GuardForecast.h"
#include "Regions.h"
#include "Strategy.h"
#include "Voyages.h"

namespace
{
using horizons::KnownMap;
using horizons::Regions;

const ObjectInstanceID nearGuard(7), farGuard(8);

/// Three rooms in a row with a wall between each two. Each wall has one door, and a guard in it
/// holds the tiles around it.
KnownMap rooms()
{
	KnownMap map(int3(19, 5, 1), KnownMap::Tile::OPEN);
	for(int y = 0; y < 5; ++y)
		for(const int wall : {6, 12})
			if(y != 2)
				map.tiles[map.index(int3(wall, y, 0))] = KnownMap::Tile::SOLID;
	const auto guard = [&](ObjectInstanceID id, int x)
	{
		KnownMap::Blocker blocker{id, {}};
		for(int dx = -1; dx <= 1; ++dx)
			for(int dy = -1; dy <= 1; ++dy)
				blocker.tiles.emplace_back(x + dx, 2 + dy, 0);
		map.blockers.push_back(blocker);
	};
	guard(nearGuard, 6);
	guard(farGuard, 12);
	return map;
}

std::vector<ObjectInstanceID> exitsOf(const Regions & regions)
{
	std::vector<ObjectInstanceID> result;
	for(const int exit : regions.exits())
		result.push_back(regions.areas()[exit].blocker);
	return result;
}
}

TEST(HorizonsRegions, aGuardedDoorCutsTheLandAndIsTheOnlyExit)
{
	const Regions regions(rooms(), {int3(1, 2, 0)});
	const int home = regions.areaAt(int3(0, 0, 0));
	const int middle = regions.areaAt(int3(9, 0, 0));
	const int farthest = regions.areaAt(int3(18, 4, 0));
	ASSERT_GE(home, 0);
	EXPECT_NE(home, middle);
	EXPECT_NE(middle, farthest);
	EXPECT_TRUE(regions.areas()[home].reached);
	EXPECT_FALSE(regions.areas()[middle].reached);
	EXPECT_EQ(regions.areaAt(int3(6, 0, 0)), -1) << "a wall belongs to no area";
	EXPECT_EQ(exitsOf(regions), std::vector<ObjectInstanceID>{nearGuard}) << "the far guard cannot be walked up to yet";
}

TEST(HorizonsRegions, landNobodyReachesIsCountedBehindTheExitWithTheBlockersOnTheWay)
{
	const Regions regions(rooms(), {int3(1, 2, 0)});
	std::map<int,int> depths;
	const auto exits = regions.exits();
	ASSERT_EQ(exits.size(), 1u);
	for(const auto & [area, depth] : regions.beyond(exits.front()))
		depths[area] = depth;
	EXPECT_EQ(depths.at(exits.front()), 0) << "the tiles the guard holds itself";
	EXPECT_EQ(depths.at(regions.areaAt(int3(9, 0, 0))), 0);
	EXPECT_EQ(depths.at(regions.areaAt(int3(12, 2, 0))), 1);
	EXPECT_EQ(depths.at(regions.areaAt(int3(18, 0, 0))), 1) << "one more guard on the way";
	EXPECT_FALSE(depths.contains(regions.areaAt(int3(0, 0, 0)))) << "land already reached is not opened";
}

TEST(HorizonsRegions, everyHeroAndTownExtendsTheReachedLand)
{
	const Regions regions(rooms(), {int3(1, 2, 0), int3(18, 4, 0)});
	EXPECT_EQ(exitsOf(regions), (std::vector<ObjectInstanceID>{nearGuard, farGuard}));
}

TEST(HorizonsRegions, aKnownGateReachesDistantLandOnlyInItsOwnDirection)
{
	auto map = rooms();
	map.passages.emplace_back(int3(0, 4, 0), int3(18, 4, 0));
	const Regions there(map, {int3(1, 2, 0)});
	EXPECT_TRUE(there.areas()[there.areaAt(int3(18, 0, 0))].reached);
	const Regions back(map, {int3(18, 0, 0)});
	EXPECT_FALSE(back.areas()[back.areaAt(int3(0, 0, 0))].reached);
}

TEST(HorizonsRegions, landAtTheFogIsMarkedAsFrontier)
{
	auto map = rooms();
	for(int y = 0; y < 5; ++y)
		map.tiles[map.index(int3(18, y, 0))] = KnownMap::Tile::HIDDEN;
	const Regions regions(map, {int3(1, 2, 0)});
	EXPECT_EQ(regions.areas()[regions.areaAt(int3(0, 0, 0))].frontier, 0);
	EXPECT_EQ(regions.areas()[regions.areaAt(int3(17, 0, 0))].frontier, 5);
}

TEST(HorizonsRegions, twoGuardsSideBySideAreEachOthersWay)
{
	KnownMap map(int3(9, 1, 1), KnownMap::Tile::OPEN);
	map.blockers.push_back({nearGuard, {int3(2, 0, 0), int3(3, 0, 0), int3(4, 0, 0)}});
	map.blockers.push_back({farGuard, {int3(4, 0, 0), int3(5, 0, 0), int3(6, 0, 0)}});
	const Regions regions(map, {int3(0, 0, 0)});
	EXPECT_EQ(exitsOf(regions), std::vector<ObjectInstanceID>{nearGuard});
	const auto beyond = regions.beyond(regions.exits().front());
	const auto end = std::ranges::find(beyond, regions.areaAt(int3(8, 0, 0)), &Regions::Beyond::area);
	ASSERT_NE(end, beyond.end());
	EXPECT_EQ(end->depth, 1);
}

TEST(HorizonsRegions, aPlaceAcrossTheFogLeadsToTheNearestLandAnArmyGetsTo)
{
	// Reached land, a guarded door, a strip behind it, fog, and an island of known land beyond.
	KnownMap map(int3(20, 3, 1), KnownMap::Tile::OPEN);
	for(int y = 0; y < 3; ++y)
		for(int x = 10; x < 15; ++x)
			map.tiles[map.index(int3(x, y, 0))] = KnownMap::Tile::HIDDEN;
	const int3 town(17, 1, 0);
	const Regions open(map, {int3(1, 1, 0)});
	const auto lead = open.leadTo(map, town, 16);
	ASSERT_TRUE(lead);
	EXPECT_TRUE(open.areas()[lead->area].reached);
	EXPECT_EQ(lead->tile.x, 9);
	EXPECT_EQ(lead->steps, 8);
	EXPECT_FALSE(open.leadTo(map, town, 7)) << "further than the limit";
	map.blockers.push_back({nearGuard, {int3(4, 0, 0), int3(4, 1, 0), int3(4, 2, 0)}});
	const Regions guarded(map, {int3(1, 1, 0)});
	const auto behind = guarded.leadTo(map, town, 16);
	ASSERT_TRUE(behind);
	EXPECT_EQ(behind->area, guarded.areaAt(int3(9, 1, 0))) << "the land behind the guard is what it makes worth opening";
	for(int y = 0; y < 3; ++y)
		map.tiles[map.index(int3(12, y, 0))] = KnownMap::Tile::SOLID;
	const Regions walled(map, {int3(1, 1, 0)});
	EXPECT_FALSE(walled.leadTo(map, town, 40)) << "known rock is no way";
}

TEST(HorizonsRegions, waterEndsTheLandButABoatPutsAshoreOnItsCoasts)
{
	// Home, a strait five tiles wide with its far side in the fog, and an island.
	KnownMap map(int3(20, 5, 1), KnownMap::Tile::OPEN);
	for(int y = 0; y < 5; ++y)
		for(int x = 5; x < 10; ++x)
			map.tiles[map.index(int3(x, y, 0))] = y == 4 ? KnownMap::Tile::HIDDEN : KnownMap::Tile::WATER;
	const Regions regions(map, {int3(1, 1, 0)});
	const int home = regions.areaAt(int3(4, 2, 0));
	const int island = regions.areaAt(int3(10, 2, 0));
	EXPECT_TRUE(regions.areas()[home].reached);
	EXPECT_FALSE(regions.areas()[island].reached);
	const horizons::Waters waters(map, regions, int3(5, 1, 0));
	EXPECT_EQ(waters.coasts, (std::set<int>{home, island}));
	EXPECT_EQ(waters.frontier, 5) << "the row next to the fog";
	EXPECT_TRUE(waters.contains(map, int3(9, 3, 0)));
	EXPECT_FALSE(waters.contains(map, int3(10, 3, 0)));
	EXPECT_TRUE(horizons::Waters(map, regions, int3(1, 1, 0)).coasts.empty()) << "no boat is launched on land";
}

TEST(HorizonsRegions, aPlaceBehindTheSeaLeadsToTheNearestWater)
{
	KnownMap map(int3(20, 1, 1), KnownMap::Tile::OPEN);
	for(int x = 5; x < 10; ++x)
		map.tiles[map.index(int3(x, 0, 0))] = KnownMap::Tile::WATER;
	for(int x = 10; x < 14; ++x)
		map.tiles[map.index(int3(x, 0, 0))] = KnownMap::Tile::HIDDEN;
	const Regions regions(map, {int3(1, 0, 0)});
	EXPECT_FALSE(regions.leadTo(map, int3(16, 0, 0), 16)) << "nobody walks across water";
	const auto shore = Regions::leadToWater(map, int3(16, 0, 0), 16);
	ASSERT_TRUE(shore);
	EXPECT_EQ(shore->tile, int3(9, 0, 0));
	EXPECT_FALSE(Regions::leadToWater(map, int3(16, 0, 0), 6));
}

TEST(HorizonsGoals, requiredPowerCoversTheLargestGuardAndAMarginOverTheExpectedOne)
{
	EXPECT_DOUBLE_EQ(horizons::requiredPower(3500, 4900, 1.5, 2), 7350) << "20 to 49 creatures: the top of the band decides";
	EXPECT_DOUBLE_EQ(horizons::requiredPower(800, 900, 1.5, 2), 1600) << "5 to 9 creatures: a narrow band keeps the margin";
}

TEST(HorizonsRegions, whatALandingOpensEndsAtAGuardTheArmyCannotBeat)
{
	const Regions regions(rooms(), {int3(1, 2, 0)});
	const int middle = regions.areaAt(int3(9, 0, 0));
	const int farthest = regions.areaAt(int3(18, 0, 0));
	const auto home = regions.walkable({int3(1, 2, 0)});
	const auto opens = [&](std::function<bool(ObjectInstanceID)> passable)
	{
		std::map<int,int> depths;
		for(const auto & [area, depth] : regions.opened({middle}, home, passable))
			depths[area] = depth;
		return depths;
	};
	const auto strong = opens([](ObjectInstanceID) { return true; });
	EXPECT_EQ(strong.at(middle), 0);
	EXPECT_EQ(strong.at(farthest), 1);
	EXPECT_FALSE(strong.contains(regions.areaAt(int3(0, 0, 0)))) << "home is no gain";
	const auto weak = opens([](ObjectInstanceID guard) { return guard != farGuard; });
	EXPECT_EQ(weak.at(middle), 0);
	EXPECT_FALSE(weak.contains(farthest));
}
