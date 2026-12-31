/*
 * MapObjectLists.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/int3.h"
#include "../../lib/mapping/MapTilesStorage.h"

/// Which objects are drawn on each tile, lowest first. Also keeps the few that reach over the edge of the map.
template<typename ObjectList>
class MapObjectLists
{
	MapTilesStorage<ObjectList> inMap;
	std::map<int3, ObjectList> beyondEdge;
	ObjectList none;

public:
	explicit MapObjectLists(const int3 & mapSize)
		: inMap(mapSize)
	{
	}

	bool isInMap(const int3 & tile) const
	{
		const int3 & size = inMap.size();
		return tile.x >= 0 && tile.y >= 0 && tile.z >= 0 && tile.x < size.x && tile.y < size.y && tile.z < size.z;
	}

	/// The tile of the map next to one beyond its edge; a tile of the map itself stays the same.
	int3 nearestInMap(const int3 & tile) const
	{
		const int3 & size = inMap.size();
		return int3(std::clamp(tile.x, 0, size.x - 1), std::clamp(tile.y, 0, size.y - 1), tile.z);
	}

	const ObjectList & operator[](const int3 & tile) const
	{
		if(isInMap(tile))
			return inMap[tile];
		const auto found = beyondEdge.find(tile);
		return found == beyondEdge.end() ? none : found->second;
	}

	/// To add an object to a tile
	ObjectList & edit(const int3 & tile)
	{
		return isInMap(tile) ? inMap[tile] : beyondEdge[tile];
	}

	void remove(const int3 & tile, const typename ObjectList::value_type & object)
	{
		if(isInMap(tile))
		{
			vstd::erase(inMap[tile], object);
			return;
		}
		const auto found = beyondEdge.find(tile);
		if(found == beyondEdge.end())
			return;
		vstd::erase(found->second, object);
		if(found->second.empty())
			beyondEdge.erase(found);
	}
};
