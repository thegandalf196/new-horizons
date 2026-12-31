/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/lobby/MapPictureCache.h"

namespace
{
MapPictureCache::Levels pictureOfWidth(int width)
{
	return {{Point(width, 1), {}}};
}
}

TEST(MapPictureCache, KeepsAMapUntilItsFileChanges)
{
	MapPictureCache cache;
	const MapPictureCache::File file{"map", 10, 20};
	EXPECT_EQ(cache.find(file), nullptr);
	cache.store(file, pictureOfWidth(1));
	ASSERT_NE(cache.find(file), nullptr);
	EXPECT_EQ(cache.find(file)->front().size.x, 1);
	EXPECT_EQ(cache.find({"other", 10, 20}), nullptr);
	EXPECT_EQ(cache.find({"map", 11, 20}), nullptr);
	EXPECT_EQ(cache.find({"map", 10, 21}), nullptr);

	cache.store({"map", 11, 21}, pictureOfWidth(2));
	EXPECT_EQ(cache.find(file), nullptr);
	ASSERT_NE(cache.find({"map", 11, 21}), nullptr);
	EXPECT_EQ(cache.find({"map", 11, 21})->front().size.x, 2);
}

TEST(MapPictureCache, RemembersAMapThatCannotBeRead)
{
	MapPictureCache cache;
	cache.store({"damaged", 1, 1}, {});
	ASSERT_NE(cache.find({"damaged", 1, 1}), nullptr);
	EXPECT_TRUE(cache.find({"damaged", 1, 1})->empty());
}

TEST(MapPictureCache, DoesNotGrowWithoutEnd)
{
	MapPictureCache cache;
	for(size_t map = 0; map <= MapPictureCache::MOST_MAPS; ++map)
		cache.store({std::to_string(map), 1, 1}, pictureOfWidth(1));
	EXPECT_EQ(cache.find({"0", 1, 1}), nullptr);
	EXPECT_NE(cache.find({std::to_string(MapPictureCache::MOST_MAPS), 1, 1}), nullptr);
}
