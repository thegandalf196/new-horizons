/*
 * SightWatch.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../int3.h"
#include "../mapping/MapTilesStorage.h"

class CGameState;
class CGObjectInstance;
struct CPackForClient;

/// Which explored tiles each team sees at this moment. For every team and tile it counts the
/// team's objects that watch the tile, and follows every pack that moves or changes such an object.
///
/// Prototype behind the developer setting newHorizons.sightWatchStage. The counts are derived
/// from the game state and are not saved: they are built at start and load, and built again
/// at each turn start, where a difference from the followed counts is reported as an error.
class DLL_LINKAGE SightWatch
{
public:
	enum class Stage
	{
		OFF, ///< nothing is counted; an explored tile counts as seen
		COUNT, ///< counts are kept, no rule reads them
		CONCEAL ///< heroes and boats out of sight are also hidden from the players' callbacks
	};

	/// Stage the developer setting asks for.
	static Stage configuredStage();
	/// Tiles around itself that an object of a player watches. Exploring keeps getSightRadius().
	static int watchRadius(const CGObjectInstance & object);

	void start(const CGameState & gs, Stage requested);
	/// Follow a pack that was just applied. bonusesChanged: it may have changed any sight radius.
	void follow(const CGameState & gs, CPackForClient & pack, bool bonusesChanged);
	/// Build the counts anew and return how many tile counts differed from the followed ones.
	size_t rebuild(const CGameState & gs);

	bool active() const { return stage != Stage::OFF; }
	/// How many objects of the team watch the tile, explored or not.
	int watchers(TeamID team, const int3 & tile) const;
	/// The team has explored the tile and one of its objects watches it.
	bool isSeenNow(const CGameState & gs, TeamID team, const int3 & tile) const;
	/// Stage CONCEAL: this hero or boat, standing on the tile, is out of the player's sight.
	bool conceals(const CGameState & gs, const CGObjectInstance & object, const int3 & tile, PlayerColor player) const;

private:
	friend class SightWatchPackVisitor;

	struct Source
	{
		TeamID team;
		int3 center;
		int radius = -1;

		bool operator==(const Source & other) const = default;
	};
	using Counts = std::map<TeamID, MapTilesStorage<uint16_t>>;
	using Sources = std::map<ObjectInstanceID, Source>;

	/// What the object watches now; nothing when it has no player or left the map.
	static std::optional<Source> observe(const CGameState & gs, const CGObjectInstance * object);
	/// Change the counts from one watched disc to another, touching only the tiles that differ.
	static size_t replace(Counts & counts, const std::optional<Source> & before, const std::optional<Source> & after);
	static std::pair<Counts, Sources> count(const CGameState & gs);

	void refresh(const CGameState & gs, ObjectInstanceID id);
	void refreshHeroesAndTowns(const CGameState & gs);
	void checkAtTurnStart(const CGameState & gs, PlayerColor player);

	Stage stage = Stage::OFF;
	Counts counts;
	Sources sources;
	size_t changedCounts = 0; ///< since the last turn start
};
