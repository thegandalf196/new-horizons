/*
 * MapPreview.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "MapPreview.h"

#include "../GameEngine.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/Graphics.h"
#include "render/IRenderHandler.h"

#include "../../lib/TerrainHandler.h"
#include "../../lib/callback/EditorCallback.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/mapObjects/CGObjectInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/CMapService.h"

namespace mapPreview
{
namespace
{
ColorRGBA tileColor(const CMap & map, const TerrainTile & tile, Owners owners)
{
	if(owners == Owners::SHOWN)
		for(const ObjectInstanceID objectID : tile.blockingObjects)
		{
			const PlayerColor player = map.getObject(objectID)->getOwner();
			if(player == PlayerColor::NEUTRAL)
				return graphics->neutralColor;
			if(player.isValidPlayer())
				return graphics->playerColors[player.getNum()];
		}
	const auto * terrain = tile.getTerrain();
	return tile.blocked() && !tile.visitable() ? terrain->minimapBlocked : terrain->minimapUnblocked;
}

LevelColors levelColors(const CMap & map, int level, Owners owners)
{
	LevelColors result{Point(map.width, map.height), {}};
	result.colors.reserve(static_cast<size_t>(map.width) * map.height);
	for(int y = 0; y < map.height; ++y)
		for(int x = 0; x < map.width; ++x)
			result.colors.push_back(tileColor(map, map.getTile(int3(x, y, level)), owners));
	return result;
}

LevelColors fitted(const LevelColors & level, int longerSide)
{
	const int longer = std::max(level.size.x, level.size.y);
	LevelColors result{Point(level.size.x * longerSide / longer, level.size.y * longerSide / longer), {}};
	result.colors.reserve(static_cast<size_t>(result.size.x) * result.size.y);
	for(int y = 0; y < result.size.y; ++y)
		for(int x = 0; x < result.size.x; ++x)
			result.colors.push_back(level.colors.at((y * level.size.y / result.size.y) * level.size.x + x * level.size.x / result.size.x));
	return result;
}
}

std::unique_ptr<CMap> load(const ResourcePath & resource)
{
	try
	{
		// Reading a map for its picture asks nothing of the callback.
		EditorCallback callback(nullptr);
		return CMapService().loadMap(resource, &callback);
	}
	catch(const std::exception & e)
	{
		logGlobal->warn("Failed to generate map preview! %s", e.what());
		return nullptr;
	}
}

std::vector<std::shared_ptr<CanvasImage>> draw(const CMap * map, Owners owners)
{
	std::vector<std::shared_ptr<CanvasImage>> result;
	for(int level = 0; map && level < map->levels(); ++level)
		result.push_back(draw(levelColors(*map, level, owners)));
	return result;
}

std::vector<LevelColors> readFitted(const ResourcePath & resource, int longerSide)
{
	const auto map = load(resource);
	std::vector<LevelColors> result;
	for(int level = 0; map && level < map->levels(); ++level)
		result.push_back(fitted(levelColors(*map, level, Owners::HIDDEN), longerSide));
	return result;
}

std::shared_ptr<CanvasImage> draw(const LevelColors & level)
{
	auto image = ENGINE->renderHandler().createImage(level.size, CanvasScalingPolicy::IGNORE);
	auto canvas = image->getCanvas();
	for(int y = 0; y < level.size.y; ++y)
		for(int x = 0; x < level.size.x; ++x)
			canvas.drawPoint(Point(x, y), level.colors[static_cast<size_t>(y) * level.size.x + x]);
	return image;
}
}
