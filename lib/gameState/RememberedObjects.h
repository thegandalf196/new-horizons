/*
 * RememberedObjects.h, part of New Horizons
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
class ObjectTemplate;
class RememberedMap;
class RememberedObjectsCheck;
struct CPackForClient;

/// What a player can tell of a map object from its picture. A value: it outlives the object.
struct DLL_LINKAGE ObjectPicture
{
	MapObjectID type;
	MapObjectSubID subtype;
	int3 anchor;
	std::shared_ptr<const ObjectTemplate> appearance;
	PlayerColor owner = PlayerColor::NEUTRAL;

	ObjectPicture() = default; // for loading
	explicit ObjectPicture(const CGObjectInstance & object);

	bool operator==(const ObjectPicture & other) const = default;
	/// Tiles inside the map that the picture draws on.
	std::vector<int3> coveredTiles(const CGameState & gs) const;

	template <typename Handler> void serialize(Handler & h)
	{
		h & type;
		subtype.serializeIdentifier(h, type);
		h & anchor;
		h & appearance;
		h & owner;
	}
};

/// What each team remembers of objects that changed out of its sight. A remembered object is the
/// live one unless there is a record here, so the list holds only the differences.
/// See docs/developers/Fog_Of_War.md.
///
/// Kept while SightWatch is active, by the simulation and the client alike, and saved with the game.
class DLL_LINKAGE RememberedObjects
{
public:
	using Picture = std::optional<ObjectPicture>;
	/// The old picture, or nothing when the team does not know that the object exists.
	using Records = std::map<ObjectInstanceID, Picture>;
	/// Objects as the team last saw them, for players who ask. Every record with a picture has one, and so has an
	/// object that looks as before but may be different inside. Only while SightWatch conceals. A copy never changes.
	using StandIns = std::map<ObjectInstanceID, std::shared_ptr<const CGObjectInstance>>;

	/// The picture an object leaves in memory. Heroes and boats leave none: out of sight they are gone.
	static Picture livePicture(const CGameState & gs, ObjectInstanceID id);

	/// The team has uncovered part of the picture's place.
	static bool isExplored(const CGameState & gs, TeamID team, const ObjectPicture & picture);

	RememberedObjects();
	~RememberedObjects();
	RememberedObjects(const RememberedObjects &) = delete;
	RememberedObjects & operator=(const RememberedObjects &) = delete;

	/// Begin with what a save has brought, otherwise with nothing.
	void start(CGameState & gs);
	/// Before a pack is applied: keep the picture and the witnesses of what it is about to change.
	void prepare(CGameState & gs, CPackForClient & pack);
	/// After the pack, with SightWatch already up to date.
	void follow(CGameState & gs, CPackForClient & pack);

	/// Players are answered from maps(). Otherwise the records change nothing in the game.
	bool answers() const { return !maps.empty(); }
	/// The map as the team knows it. Lives as long as this object, so a search may keep it.
	const RememberedMap & mapOf(TeamID team) const { return *maps.at(team); }

	/// Every object whose remembered state differs from the live one.
	const Records & differences(TeamID team) const;
	const StandIns & standIns(TeamID team) const;
	/// Another number after every change of what the team remembers, also after start(). A route search
	/// for the team is out of date when this differs, just as when the map it saw has changed.
	uint64_t getRevision(TeamID team) const;
	/// The team watches part of the picture's place now.
	static bool isWatched(const CGameState & gs, TeamID team, const ObjectPicture & picture);
	/// It watches the place now, or the last pack uncovered part of it.
	bool isGlimpsed(const CGameState & gs, TeamID team, const ObjectPicture & picture) const;
	/// With the developer setting newHorizons.sightWatchCheck: compare with a full memory kept
	/// beside the records and return how many objects differ. Also done at each turn start.
	size_t verify(const CGameState & gs, const std::string & when) const;

	/// After loading, start() takes over what was read, as far as the stage in use has a need for it.
	template <typename Handler> void serialize(Handler & h)
	{
		std::map<TeamID, Kept> kept;
		if(h.saving)
			for(const auto & [team, memory] : memories)
				kept.emplace(team, Kept{memory.records, memory.standIns});
		// The copies are no part of the world, so they must not join its tree of bonuses.
		const bool worldLoads = std::exchange(h.loadingGamestate, false);
		h & kept;
		h.loadingGamestate = worldLoads;
		if(!h.saving)
			loaded = std::move(kept);
	}

private:
	friend class RememberedObjectsPackVisitor;

	struct Change
	{
		ObjectInstanceID id;
		Picture before;
		std::set<TeamID> witnesses; ///< teams that saw the object just before
	};

	/// What a save holds of one team.
	struct Kept
	{
		Records records;
		StandIns standIns;

		template <typename Handler> void serialize(Handler & h)
		{
			h & records;
			h & standIns;
		}
	};

	/// The pack may change the picture of the object.
	void expectChange(CGameState & gs, ObjectInstanceID id);
	/// Somebody does something to the object that may leave its picture as it is. What the calendar does to
	/// objects without an owner is no secret.
	void expectAct(CGameState & gs, ObjectInstanceID id);
	/// The calendar makes the object as good as new, which everybody knows.
	void expectRenewal(const CGameState & gs, ObjectInstanceID id);
	/// Copy the object for every team that knows it, does not see it and has no copy yet.
	void keepStandIns(CGameState & gs, ObjectInstanceID id);
	/// Towns of rivals change in too many ways to wait for a pack that says so.
	void keepTowns(CGameState & gs, TeamID team);
	/// The records of one team, and the tiles where seeing something can end one of them.
	struct Memory
	{
		Records records;
		StandIns standIns;
		bool unmarked = false; ///< a copy was made since mark()
		uint64_t revision = 0;
		MapTilesStorage<uint8_t> marks;
		std::vector<int3> markedTiles;

		/// Mark the remembered place of every record and the place where its object is now, and those with a copy.
		void mark(const CGameState & gs);
		bool isMarked(const int3 & tile) const { return marks[tile] != 0; }
	};

	void takeOver(const CGameState & gs, TeamID team, Memory & memory, Kept && kept);
	void record(const CGameState & gs, const Change & change);
	/// The last pack brought a marked tile into the team's view.
	bool sawMarkedTile(const CGameState & gs, TeamID team, const Memory & memory) const;
	/// End the records and copies of everything the team sees now or saw in passing, and of land that turned black again.
	void recall(const CGameState & gs, TeamID team, Memory & memory);
	void recallStandIns(const CGameState & gs, TeamID team, Memory & memory);
	void followMaps(CGameState & gs, const std::set<TeamID> & changed);

	std::map<TeamID, Kept> loaded; ///< from a save, until start()
	std::map<TeamID, Memory> memories; ///< one for every team while SightWatch is active
	std::map<TeamID, std::unique_ptr<RememberedMap>> maps; ///< of the same teams, while SightWatch conceals
	uint64_t lastRevision = 0; ///< never goes back
	uint64_t firstRevision = 0; ///< of a team without records since start()
	std::optional<Change> pending; ///< between prepare() and follow() of one pack
	std::map<TeamID, std::set<int3>> uncovered; ///< by the last pack; seen for a moment even if nobody watches the tile
	bool landHidden = false; ///< the last pack turned explored land black again
	/// Copies out of use and the day it happened. Somebody may still hold one for the rest of a turn.
	std::vector<std::pair<int, std::shared_ptr<const CGObjectInstance>>> retired;
	std::shared_ptr<RememberedObjectsCheck> check;
};
