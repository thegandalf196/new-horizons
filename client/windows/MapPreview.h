/*
 * MapPreview.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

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

/// Reads the whole map file; nothing when it cannot be read.
std::unique_ptr<CMap> load(const ResourcePath & resource);

/// One picture for each level of the map, or none without a map.
std::vector<std::shared_ptr<CanvasImage>> draw(const CMap * map, Owners owners);
}
