/*
 * MapPreview.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/Color.h"
#include "../../lib/Point.h"

class CMap;
class CanvasImage;
class ResourcePath;

/// Small pictures of a map before it is played, one pixel for each tile.
namespace mapPreview
{
enum class Owners
{
	HIDDEN,
	SHOWN ///< what belongs to a player has the player's colour
};

/// The colours of one level of a map, row after row.
struct LevelColors
{
	Point size;
	std::vector<ColorRGBA> colors;
};

/// Reads the whole map file; nothing when it cannot be read.
std::unique_ptr<CMap> load(const ResourcePath & resource);

/// One picture for each level of the map, or none without a map.
std::vector<std::shared_ptr<CanvasImage>> draw(const CMap * map, Owners owners);

/// The colours of each level without owners, fitted so that the longer side has this many pixels.
/// Uses no interface object and no image.
std::vector<LevelColors> readFitted(const ResourcePath & resource, int longerSide);

std::shared_ptr<CanvasImage> draw(const LevelColors & level);
}
