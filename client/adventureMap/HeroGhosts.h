/*
 * HeroGhosts.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/gameState/HeroSightings.h"

class CGObjectInstance;

/// A rival hero out of sight, as the map shows and describes the place where the player last saw them.
namespace heroGhosts
{

/// An object only for drawing: the hero or the boat with the number of the real hero.
std::shared_ptr<CGObjectInstance> create(ObjectInstanceID id, const HeroSighting & sighting);

/// The player's last sighting on the tile, or null.
const HeroSighting * at(const int3 & tile);

/// "Lord Haart the Knight, last seen 2 days ago"
std::string line(const HeroSighting & sighting);

/// The same with the army as it looked.
std::string description(const HeroSighting & sighting);

}
