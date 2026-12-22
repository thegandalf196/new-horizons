/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/int3.h"
#include "../../lib/constants/EntityIdentifiers.h"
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
	double worth = 0;
	std::set<int> coasts; ///< of the areas it opens
	ObjectInstanceID boat; ///< waits near the yard already
	bool built = true;     ///< whether the yard stands; an own town can still build one
};

/// Yards worth building or boarding a boat at, the most valuable first. `worth` is what each area holds
/// and `leads` what lies across the fog from a tile. A yard is left out while enough heroes sail its water.
std::vector<Voyage> planVoyages(CCallback & cb, const KnownMap & known, const Regions & regions, const std::vector<double> & worth,
	const std::map<int3,double> & leads);
/// The yard as the server's boat order names it; nullptr for any other object.
const IShipyard * yardAt(CCallback & cb, ObjectInstanceID yard);
}
