/*
 * GuardRules.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "TerrainTile.h"
#include "../mapObjects/CGObjectInstance.h"
#include "../mapObjects/ObjectTemplate.h"

/// Which wandering monsters guard a tile. The live map and the map a player remembers follow the same
/// rules: World answers isInTheMap(tile), getTile(tile) and getObject(id).
namespace guardRules
{
/// The objects on the tile let a visitor in from the neighbour.
template<typename World>
bool visitableFrom(const World & world, const int3 & neighbour, const TerrainTile & tile, const int3 & position)
{
	if(!tile.entrableTerrain()) //rock is never accessible
		return false;
	for(const auto & id : tile.visitableObjects)
	{
		if(!vstd::contains(tile.blockingObjects, id)) //this visitable object is not blocking, ignore
			continue;
		if(!world.getObject(id)->appearance->isVisitableFrom(neighbour.x - position.x, neighbour.y - position.y))
			return false;
	}
	return true;
}

/// Calls found(monster, its tile) for every monster that can attack on the tile, until found returns true:
/// first those on the tile, then around it from the top left, column by column. A monster on the tile is met twice.
template<typename World, typename Found>
void visitGuards(const World & world, const int3 & position, const Found & found)
{
	if(!world.isInTheMap(position))
		return;
	const TerrainTile & tile = world.getTile(position);
	for(const auto & id : tile.visitableObjects)
		if(const auto * object = world.getObject(id); object->ID == Obj::MONSTER && found(object, position))
			return;
	for(int dx = -1; dx <= 1; ++dx)
		for(int dy = -1; dy <= 1; ++dy)
		{
			const int3 place = position + int3(dx, dy, 0);
			if(!world.isInTheMap(place))
				continue;
			const TerrainTile & near = world.getTile(place);
			if(!near.visitable() || near.isWater() != tile.isWater())
				continue;
			for(const auto & id : near.visitableObjects)
				if(const auto * object = world.getObject(id); object->ID == Obj::MONSTER
					&& visitableFrom(world, place, tile, position) && found(object, place))
					return;
		}
}

template<typename World>
int3 guardPosition(const World & world, const int3 & position)
{
	int3 result(-1, -1, -1);
	visitGuards(world, position, [&](const CGObjectInstance *, const int3 & place)
	{
		result = place;
		return true;
	});
	return result;
}

template<typename World>
std::vector<const CGObjectInstance *> guards(const World & world, const int3 & position)
{
	std::vector<const CGObjectInstance *> result;
	visitGuards(world, position, [&](const CGObjectInstance * monster, const int3 &)
	{
		result.push_back(monster);
		return false;
	});
	return result;
}
}
