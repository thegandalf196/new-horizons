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
class TeamSight;
struct CPackForClient;

/// Sight that outlasts its cause, such as a visited observatory: the team watches the disc until a day ends.
struct DLL_LINKAGE TimedWatch
{
	TeamID team;
	int3 center;
	int radius = 0;

	bool operator<(const TimedWatch & other) const { return std::tie(team, center, radius) < std::tie(other.team, other.center, other.radius); }
};

/// Land inside the disc is dark for every team but the spared one: only what stands close by is seen.
struct DLL_LINKAGE DarkArea
{
	TeamID spared = TeamID::NO_TEAM;
	int3 center;
	int radius = 0;

	bool operator<(const DarkArea & other) const { return std::tie(spared, center, radius) < std::tie(other.spared, other.center, other.radius); }
};

/// Which explored tiles each team sees at this moment. For every team and tile it counts the
/// team's objects that watch the tile, and follows every pack that moves or changes such an object.
/// See docs/developers/Fog_Of_War.md.
///
/// Runs in matches with the Fog of War rule, or by the developer setting newHorizons.sightWatchStage. The counts are derived
/// from the game state and are not saved: they are built at start and load. With the developer
/// setting newHorizons.sightWatchCheck they are also built again at each turn start, where a
/// difference from the followed counts is reported as an error.
class DLL_LINKAGE SightWatch
{
public:
	enum class Stage
	{
		OFF, ///< nothing is counted; an explored tile counts as seen
		COUNT, ///< counts are kept, no rule reads them
		CONCEAL ///< heroes and boats out of sight are also hidden from the players' callbacks
	};

	/// Stage of a match: the whole rule with Fog of War, otherwise what the developer setting asks for.
	static Stage configuredStage(bool fogOfWarRule);
	/// Tiles around itself that an object of a player watches. Exploring keeps getSightRadius().
	static int watchRadius(const CGObjectInstance & object);

	void start(const CGameState & gs, Stage requested);
	/// Follow a pack that was just applied. bonusesChanged: it may have changed any sight radius.
	void follow(const CGameState & gs, CPackForClient & pack, bool bonusesChanged);
	/// Build the counts anew and return how many tile counts differed from the followed ones.
	size_t rebuild(const CGameState & gs);

	bool active() const { return stage != Stage::OFF; }
	/// Another value after every change of the counts, also after start().
	uint64_t getRevision() const { return revision; }
	/// Tiles that may have come into the team's view since settle(). They need not be explored.
	const std::vector<int3> & cameIntoView(TeamID team) const;
	/// Tiles that may have gone out of it.
	const std::vector<int3> & wentOutOfView(TeamID team) const;
	/// The last pack is dealt with: what it changed in the view is no longer new.
	void settle();
	/// How many objects and timed watches of the team watch the tile, explored or not.
	int watchers(TeamID team, const int3 & tile) const;
	/// How many of them are so close that they see the tile in the dark.
	int nearWatchers(TeamID team, const int3 & tile) const;
	/// The tile lies in an area that is dark for the team.
	bool isDark(TeamID team, const int3 & tile) const;

	/// Watch or darken up to and including the day. Repeating it can only prolong it.
	void watchUntil(const TimedWatch & watch, int lastDay);
	void darkenUntil(const DarkArea & area, int lastDay);

	/// Answers for one team about many tiles, with the team looked up once. Take a new one after every pack.
	TeamSight sightOf(const CGameState & gs, TeamID team) const;
	/// The team has explored the tile and watches it; in the dark, from close by.
	bool isSeenNow(const CGameState & gs, TeamID team, const int3 & tile) const;
	/// Stage CONCEAL: this hero or boat, standing on the tile, is out of the player's sight.
	bool conceals(const CGameState & gs, const CGObjectInstance & object, const int3 & tile, PlayerColor player) const;
	bool conceals(const CGameState & gs, const CGObjectInstance & object, const int3 & tile, TeamID viewer) const;
	bool conceals() const { return stage == Stage::CONCEAL; }

private:
	friend class SightWatchPackVisitor;
	friend class TeamSight;

	struct Source
	{
		TeamID team;
		int3 center;
		int radius = -1;

		bool operator==(const Source & other) const = default;
	};
	struct TileCounts
	{
		uint16_t all = 0; ///< everything that watches the tile
		uint16_t nearby = 0; ///< the part that would see it in the dark
		uint16_t dark = 0; ///< areas that darken the tile for the team

		bool operator==(const TileCounts & other) const = default;
	};
	struct TeamCounts
	{
		MapTilesStorage<TileCounts> tiles;
		std::vector<int3> cameIntoView; ///< see SightWatch::cameIntoView
		std::vector<int3> wentOutOfView;
	};
	using Counts = std::map<TeamID, TeamCounts>;
	using Sources = std::map<ObjectInstanceID, Source>;
	struct Disc
	{
		int3 center;
		int radius = -1;

		bool operator==(const Disc & other) const = default;
	};

	/// What the object watches now; nothing when it has no player or left the map.
	static std::optional<Source> observe(const CGameState & gs, const CGObjectInstance * object);
	/// Change the counts from one source to another.
	static size_t replace(Counts & counts, const std::optional<Source> & before, const std::optional<Source> & after);
	/// Change one kind of count from one disc to another, touching only the tiles that differ.
	static size_t repaint(TeamCounts & team, uint16_t TileCounts::* kind, const std::optional<Disc> & before, const std::optional<Disc> & after);
	static size_t darken(Counts & counts, const DarkArea & area, bool dark);
	std::pair<Counts, Sources> count(const CGameState & gs) const;

	void refresh(const CGameState & gs, ObjectInstanceID id);
	void noteChanges(size_t changed);
	/// Look again at the heroes and towns whose bonuses changed since the last look.
	void refreshChangedBonuses(const CGameState & gs);
	/// End the timed watches and dark areas whose last day is over.
	void expire(const CGameState & gs);
	void checkAtTurnStart(const CGameState & gs, PlayerColor player);

	Stage stage = Stage::OFF;
	Counts counts;
	Sources sources;
	std::map<ObjectInstanceID, int32_t> bonusVersions; ///< of each hero and town at the last look
	std::map<TimedWatch, int> timedWatches; ///< with the last day; not derived, to be saved with the first rule that adds one
	std::map<DarkArea, int> darkAreas; ///< likewise
	bool checked = false; ///< compare with a full rebuild at each turn start
	size_t changedCounts = 0; ///< since the last turn start
	uint64_t revision = 0;
};

/// What one team sees, see SightWatch::sightOf
class DLL_LINKAGE TeamSight
{
	friend class SightWatch;

	const MapTilesStorage<uint8_t> * explored = nullptr; ///< nullptr: the team knows nothing
	const MapTilesStorage<SightWatch::TileCounts> * counts = nullptr; ///< nullptr: all explored land is seen

	bool knows(const int3 & tile) const;

public:
	/// See SightWatch::isSeenNow
	bool isSeenNow(const int3 & tile) const;
	/// Explored, but nobody watches it now.
	bool isRemembered(const int3 & tile) const;
};
