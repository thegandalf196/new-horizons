/*
 * MapRendererContext.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "MapRendererContextState.h"

#include "IMapRendererContext.h"
#include "mapHandler.h"

#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../adventureMap/AdventureMapInterface.h"

#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CRewardableObject.h"
#include "../../lib/mapping/CMap.h"

MapRendererContextState::MapRendererContextState()
	: objects(GAME->interface()->cb->getMapSize())
{
	logGlobal->debug("Loading map objects");
	for(const auto * obj : GAME->interface()->cb->getKnownObjects())
		addObject(obj);
	logGlobal->debug("Done loading map objects");
}

void MapRendererContextState::addObject(const CGObjectInstance * obj)
{
	if(!obj)
		return;

	removeObject(obj->id);
	place(*obj);
}

void MapRendererContextState::addGhost(std::shared_ptr<const CGObjectInstance> ghost)
{
	removeObject(ghost->id);
	const auto & object = *ghost;
	ghosts[object.id] = std::move(ghost);
	place(object);
}

const CGObjectInstance * MapRendererContextState::find(ObjectInstanceID id) const
{
	if(const auto ghost = ghosts.find(id); ghost != ghosts.end())
		return ghost->second.get();
	const auto * told = GAME->interface()->cb->getObjInstance(id);
	return told ? told : GAME->map().getMap()->getObject(id);
}

bool MapRendererContextState::isBelow(ObjectInstanceID left, ObjectInstanceID right) const
{
	const auto * leftObject = find(left);
	const auto * rightObject = find(right);
	// One that is gone stays in the list only until the view has followed the memory.
	// Until then it comes first, so that the order stays a strict one.
	if(!leftObject || !rightObject)
		return !leftObject && rightObject;
	return CMap::compareObjectBlitOrder(leftObject, rightObject);
}

/// The flag of a weekly structure may stand above the top row of the map, and its owner has to be seen there too.
static bool reachesOverMapEdge(const CGObjectInstance & object)
{
	const auto * rewardable = dynamic_cast<const CRewardableObject *>(&object);
	return rewardable && rewardable->isWeeklyStructure();
}

void MapRendererContextState::place(const CGObjectInstance & object)
{
	const auto inOrder = [this](ObjectInstanceID left, ObjectInstanceID right) { return isBelow(left, right); };
	const int3 anchor = object.anchorPos();
	shown[object.id] = {&object, anchor};
	const bool overEdge = reachesOverMapEdge(object);
	for(int fx = 0; fx < object.getWidth(); ++fx)
	{
		for(int fy = 0; fy < object.getHeight(); ++fy)
		{
			const int3 currTile(anchor.x - fx, anchor.y - fy, anchor.z);

			if((overEdge || objects.isInMap(currTile)) && object.coveringAt(currTile))
			{
				auto & container = objects.edit(currTile);
				container.insert(std::ranges::upper_bound(container, object.id, inOrder), object.id);
				usedTiles[object.id].push_back(currTile);
			}
		}
	}
}

void MapRendererContextState::addMovingObject(const CGObjectInstance * object, const int3 & tileFrom, const int3 & tileDest)
{
	removeObject(object->id);
	shown[object->id] = {object, object->anchorPos()};
	const auto inOrder = [this](ObjectInstanceID left, ObjectInstanceID right) { return isBelow(left, right); };
	int xFrom = std::min(tileFrom.x, tileDest.x) - object->getWidth();
	int xDest = std::max(tileFrom.x, tileDest.x);
	int yFrom = std::min(tileFrom.y, tileDest.y) - object->getHeight();
	int yDest = std::max(tileFrom.y, tileDest.y);

	for(int x = xFrom; x <= xDest; ++x)
	{
		for(int y = yFrom; y <= yDest; ++y)
		{
			int3 currTile(x, y, object->anchorPos().z);

			if(GAME->interface()->cb->isInTheMap(currTile))
			{
				auto & container = objects.edit(currTile);
				auto position = std::ranges::upper_bound(container, object->id, inOrder);
				container.insert(position, object->id);

				usedTiles[object->id].push_back(currTile);
			}
		}
	}
}

void MapRendererContextState::removeObject(ObjectInstanceID object)
{
	shown.erase(object);
	ghosts.erase(object);
	const auto tiles = usedTiles.find(object);
	if(tiles == usedTiles.end())
		return;
	for(const auto & usedTile : tiles->second)
		objects.remove(usedTile, object);
	usedTiles.erase(tiles);
}

bool MapRendererContextState::isShown(const CGObjectInstance & object) const
{
	const auto known = shown.find(object.id);
	return known != shown.end() && known->second == std::pair(&object, object.anchorPos());
}
