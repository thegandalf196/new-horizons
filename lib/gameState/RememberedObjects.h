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

	explicit ObjectPicture(const CGObjectInstance & object);

	bool operator==(const ObjectPicture & other) const = default;
	/// Tiles inside the map that the picture draws on.
	std::vector<int3> coveredTiles(const CGameState & gs) const;
};

/// What each team remembers of objects that changed out of its sight. A remembered object is the
/// live one unless there is a record here, so the list holds only the differences.
/// See docs/developers/Fog_Of_War.md.
///
/// Kept while SightWatch is active, by the simulation and the client alike. Not saved yet.
class DLL_LINKAGE RememberedObjects
{
public:
	/// The old picture, or nothing when the team does not know that the object exists.
	using Record = std::optional<ObjectPicture>;
	using Records = std::map<ObjectInstanceID, Record>;

	/// The picture an object leaves in memory. Heroes and boats leave none: out of sight they are gone.
	static Record livePicture(const CGameState & gs, ObjectInstanceID id);

	/// The team has uncovered part of the picture's place.
	static bool isExplored(const CGameState & gs, TeamID team, const ObjectPicture & picture);

	void start(const CGameState & gs);
	/// Before a pack is applied: keep the picture and the witnesses of what it is about to change.
	void prepare(const CGameState & gs, CPackForClient & pack);
	/// After the pack, with SightWatch already up to date.
	void follow(const CGameState & gs, CPackForClient & pack);

	/// Every object whose remembered state differs from the live one.
	const Records & differences(TeamID team) const;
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

private:
	friend class RememberedObjectsPackVisitor;

	struct Change
	{
		ObjectInstanceID id;
		Record before;
		std::set<TeamID> witnesses; ///< teams that saw the object just before
	};

	void expectChange(const CGameState & gs, ObjectInstanceID id);
	/// The records of one team, and the tiles where seeing something can end one of them.
	struct Memory
	{
		Records records;
		uint64_t revision = 0;
		MapTilesStorage<uint8_t> marks;
		std::vector<int3> markedTiles;

		/// Mark the remembered place of every record and the place where its object is now.
		void mark(const CGameState & gs);
		bool isMarked(const int3 & tile) const { return marks[tile] != 0; }
	};

	void record(const CGameState & gs, const Change & change);
	/// The last pack brought a marked tile into the team's view.
	bool sawMarkedTile(const CGameState & gs, TeamID team, const Memory & memory) const;
	/// End the records of everything the team sees now or saw in passing, and of land that turned black again.
	void recall(const CGameState & gs, TeamID team, Memory & memory);

	std::map<TeamID, Memory> memories;
	uint64_t lastRevision = 0; ///< never goes back
	uint64_t firstRevision = 0; ///< of a team without records since start()
	std::optional<Change> pending; ///< between prepare() and follow() of one pack
	std::map<TeamID, std::set<int3>> uncovered; ///< by the last pack; seen for a moment even if nobody watches the tile
	bool landHidden = false; ///< the last pack turned explored land black again
	std::shared_ptr<RememberedObjectsCheck> check;
};
