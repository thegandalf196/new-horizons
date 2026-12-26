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
#include "../../lib/mapping/CMap.h"

const CGObjectInstance * shownObject(ObjectInstanceID id)
{
	const auto * told = GAME->interface()->cb->getObjInstance(id);
	return told ? told : GAME->map().getMap()->getObject(id);
}

static bool compareObjectBlitOrder(ObjectInstanceID left, ObjectInstanceID right)
{
	const auto * leftObject = shownObject(left);
	const auto * rightObject = shownObject(right);
	// One that is gone stays in the list only until the view has followed the memory.
	// Until then it comes first, so that the order stays a strict one.
	if(!leftObject || !rightObject)
		return !leftObject && rightObject;
	return CMap::compareObjectBlitOrder(leftObject, rightObject);
}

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
	shown[obj->id] = {obj, obj->anchorPos()};
	for(int fx = 0; fx < obj->getWidth(); ++fx)
	{
		for(int fy = 0; fy < obj->getHeight(); ++fy)
		{
			int3 currTile(obj->anchorPos().x - fx, obj->anchorPos().y - fy, obj->anchorPos().z);

			if(GAME->interface()->cb->isInTheMap(currTile) && obj->coveringAt(currTile))
			{
				auto & container = objects[currTile];
				auto position = std::ranges::upper_bound(container, obj->id, compareObjectBlitOrder);
				container.insert(position, obj->id);

				usedTiles[obj->id].push_back(currTile);
			}
		}
	}
}

void MapRendererContextState::addMovingObject(const CGObjectInstance * object, const int3 & tileFrom, const int3 & tileDest)
{
	removeObject(object->id);
	shown[object->id] = {object, object->anchorPos()};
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
				auto & container = objects[currTile];
				auto position = std::ranges::upper_bound(container, object->id, compareObjectBlitOrder);
				container.insert(position, object->id);

				usedTiles[object->id].push_back(currTile);
			}
		}
	}
}

void MapRendererContextState::removeObject(ObjectInstanceID object)
{
	shown.erase(object);
	const auto tiles = usedTiles.find(object);
	if(tiles == usedTiles.end())
		return;
	for(const auto & usedTile : tiles->second)
		vstd::erase(objects[usedTile], object);
	usedTiles.erase(tiles);
}

bool MapRendererContextState::isShown(const CGObjectInstance & object) const
{
	const auto known = shown.find(object.id);
	return known != shown.end() && known->second == std::pair(&object, object.anchorPos());
}
