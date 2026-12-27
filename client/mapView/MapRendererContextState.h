/*
 * MapRendererContext.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/GameConstants.h"
#include "../../lib/mapping/MapTilesStorage.h"
#include "../../lib/int3.h"

#include <boost/container/small_vector.hpp>

struct ObjectPosInfo;
class CGObjectInstance;

class IMapRendererContext;

// from VwSymbol.def
enum class EWorldViewIcon
{
	TOWN = 0,
	HERO = 1,
	ARTIFACT = 2,
	TELEPORT = 3,
	GATE = 4,
	MINE_WOOD = 5,
	MINE_MERCURY = 6,
	MINE_STONE = 7,
	MINE_SULFUR = 8,
	MINE_CRYSTAL = 9,
	MINE_GEM = 10,
	MINE_GOLD = 11,
	RES_WOOD = 12,
	RES_MERCURY = 13,
	RES_STONE = 14,
	RES_SULFUR = 15,
	RES_CRYSTAL = 16,
	RES_GEM = 17,
	RES_GOLD = 18,

	ICONS_PER_PLAYER = 19,
	ICONS_TOTAL = 19 * 9 // 8 players + neutral set at the end
};

/// From NH_weeklyWorldView, which follows VwSymbol in the numbering of overlay images. Same order of owners.
enum class EWeeklyWorldViewIcon
{
	WINDMILL = 0,
	WATER_WHEEL = 1,
	MYSTICAL_GARDEN = 2,

	ICONS_PER_PLAYER = 3
};

struct MapRendererContextState
{
public:
	MapRendererContextState();

	using MapObject = ObjectInstanceID;
	using MapObjectsList = std::vector<MapObject>;
	using ObjectTilesList = boost::container::small_vector<int3, 16>;

	MapTilesStorage<MapObjectsList> objects;
	std::map<ObjectInstanceID, ObjectTilesList> usedTiles;
	/// What was added, and where it stood. Only to compare: the object may be gone.
	std::map<ObjectInstanceID, std::pair<const CGObjectInstance *, int3>> shown;

	void addObject(const CGObjectInstance * object);
	void addMovingObject(const CGObjectInstance * object, const int3 & tileFrom, const int3 & tileDest);
	/// Show where a rival hero was last seen. Any later news of the hero ends it.
	void addGhost(std::shared_ptr<const CGObjectInstance> ghost);
	bool isGhost(ObjectInstanceID id) const { return ghosts.contains(id); }
	void removeObject(ObjectInstanceID object);
	/// The object as the player knows it. One that the player no longer knows of is still found while its animation ends.
	const CGObjectInstance * find(ObjectInstanceID id) const;
	bool isShown(const CGObjectInstance & object) const;

private:
	void place(const CGObjectInstance & object);
	bool isBelow(ObjectInstanceID left, ObjectInstanceID right) const;

	std::map<ObjectInstanceID, std::shared_ptr<const CGObjectInstance>> ghosts;
};
