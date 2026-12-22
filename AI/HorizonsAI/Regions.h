/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/int3.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <functional>
#include <optional>
#include <set>
#include <utility>
#include <vector>

class CCallback;

namespace horizons
{
/// The part of the map a player knows, reduced to what decides where armies can walk.
struct DLL_LINKAGE KnownMap
{
	/// Water ends the land; only a boat crosses it.
	enum class Tile : uint8_t { HIDDEN, SOLID, OPEN, WATER };
	/// What a step from the tile costs. A road counts only between two road tiles.
	enum class Ground : uint8_t { PLAIN, ROUGH, SAND, ROAD };
	/// Something that stops an army until it is beaten or unlocked, with every tile it holds.
	struct Blocker
	{
		ObjectInstanceID object;
		std::vector<int3> tiles;
	};
	int3 size;
	std::vector<Tile> tiles;
	std::vector<Ground> ground;
	std::vector<Blocker> blockers;
	/// Known one-way connections between distant tiles; a two-way gate is listed in both directions.
	std::vector<std::pair<int3,int3>> passages;

	explicit KnownMap(const int3 & extent, Tile fill = Tile::HIDDEN);
	bool contains(const int3 & tile) const;
	size_t index(const int3 & tile) const;
};
DLL_LINKAGE KnownMap readKnownMap(CCallback & cb);

/// The known land cut into areas at its blockers. An area is either open land an army can cross
/// freely or the tiles one blocker holds.
class DLL_LINKAGE Regions
{
public:
	struct Area
	{
		ObjectInstanceID blocker = ObjectInstanceID::NONE; ///< NONE for open land.
		bool reached = false; ///< An own hero or town can walk here without passing a blocker.
		int frontier = 0; ///< Tiles that border unexplored land.
		std::vector<int> neighbours; ///< Areas an army can step into from here.
	};
	/// Land behind a blocker. `depth` counts the further blockers on the way.
	struct Beyond
	{
		int area;
		int depth;
	};

	Regions() = default;
	/// `starts` are the tiles of the player's heroes and towns.
	Regions(const KnownMap & map, const std::vector<int3> & starts);

	/// The area of a known walkable tile; -1 for any other tile.
	int areaAt(const int3 & tile) const;
	const std::vector<Area> & areas() const { return all; }
	/// Blockers an army can walk up to today: the exits of the land the player reaches.
	std::vector<int> exits() const;
	/// What passing the exit opens: the tiles it holds first, then every area not reached yet.
	std::vector<Beyond> beyond(int exit) const;
	/// The same from other areas, `depth` counting every blocker on the way, for whoever has only `known` so
	/// far. Blockers that `passable` refuses are left out with what lies behind them.
	std::vector<Beyond> opened(const std::set<int> & from, const std::vector<bool> & known, const std::function<bool(ObjectInstanceID)> & passable) const;
	/// The areas an army gets to from these tiles without passing a blocker.
	std::vector<bool> walkable(const std::vector<int3> & starts) const;

	/// Where the unexplored land around a tile nobody has a known way to most likely leads: the
	/// nearest tile of an area that an army reaches, or gets to through a blocker, counted over
	/// everything not known to be impassable.
	struct Lead
	{
		int area;
		int3 tile;
		int steps;
	};
	std::optional<Lead> leadTo(const KnownMap & map, const int3 & target, int maximumSteps) const;
	/// The same for a boat: the nearest known water, whichever sea it belongs to. The area is -1.
	static std::optional<Lead> leadToWater(const KnownMap & map, const int3 & target, int maximumSteps);

private:
	int3 size;
	std::vector<int> areaOf;
	std::vector<Area> all;
};
}
