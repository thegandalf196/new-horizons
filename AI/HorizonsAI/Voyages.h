/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/int3.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <functional>
#include <map>
#include <set>
#include <vector>

class CCallback;
class IShipyard;

namespace horizons
{
struct KnownMap;
class Regions;

/// The known water a boat launched from one tile can sail, and the land it can put ashore on.
struct DLL_LINKAGE Waters
{
	std::vector<bool> tiles;
	std::set<int> coasts; ///< areas of `Regions` with a tile next to the water
	int frontier = 0;     ///< water tiles that border unexplored tiles

	Waters(const KnownMap & known, const Regions & regions, const int3 & launch);
	bool contains(const KnownMap & known, const int3 & tile) const;
};

/// A boat that would open land or sea the player cannot get to on foot.
struct Voyage
{
	ObjectInstanceID yard; ///< an own town or a shipyard an army gets to
	int3 launch;
	double worth = 0;    ///< to the strongest army: all land it has not got to, with what it can beat there
	double scouting = 0; ///< to any other hero: only what no hero of the player has got to
	std::set<int> coasts; ///< of the areas it opens to the strongest army
	bool crewed = false; ///< enough heroes sail this water: another scout is not wanted there
	std::vector<bool> water; ///< the tiles it sails, by the known map's index
	ObjectInstanceID boat; ///< waits near the yard already
	int shut = -1; ///< the area of a yard no hero gets to yet: whoever opens that area opens the voyage
	bool reserved = false; ///< the strongest army is near enough to sail itself: nobody else takes the boat
	bool built = true;     ///< whether the yard stands; an own town can still build one
};

/// The player's strongest army: the areas it walks to, and which blockers it could open there.
struct Expedition
{
	std::vector<bool> reached;
	std::function<bool(ObjectInstanceID)> opens;
};

/// Yards worth building or boarding a boat at, the most valuable first. `worth` is what each area holds
/// and `leads` what lies across the fog from a tile. No more scouts are wanted while enough heroes sail a water.
/// A water somebody sails without a yard is listed too, for what staying aboard is worth, and so are yards behind a guard.
std::vector<Voyage> planVoyages(CCallback & cb, const KnownMap & known, const Regions & regions, const std::vector<double> & worth,
	const std::map<int3,double> & leads, const Expedition & army);
/// The yard as the server's boat order names it; nullptr for any other object.
const IShipyard * yardAt(CCallback & cb, ObjectInstanceID yard);
}
