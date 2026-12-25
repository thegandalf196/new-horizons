/*
 * RememberedObjects.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "RememberedObjects.h"

#include "CGameState.h"
#include "RememberedMap.h"
#include "RememberedObjectsCheck.h"
#include "../CConfigHandler.h"
#include "../CPlayerState.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/ObjectTemplate.h"
#include "../mapping/CMap.h"
#include "../networkPacks/NetPackVisitor.h"
#include "../networkPacks/PacksForClient.h"
#include "../serializer/CMemorySerializer.h"

namespace
{
std::shared_ptr<const CGObjectInstance> copyOf(CGameState & gs, const CGObjectInstance & object)
{
	auto copy = CMemorySerializer::deepCopyShared(object, &gs);
	if(auto * town = dynamic_cast<CGTownInstance *>(copy.get()))
		town->forgetHeroes();
	return copy;
}
}

/// Finds the object whose picture a pack changes, and the land it uncovers.
class RememberedObjectsPackVisitor final : public ICPackVisitor
{
	RememberedObjects & memory;
	CGameState & gs;

	void uncover(PlayerColor player, const FowTilesType & tiles)
	{
		const auto state = gs.players.find(player);
		if(state != gs.players.end())
			memory.uncovered[state->second.team].insert(tiles.begin(), tiles.end());
	}

public:
	RememberedObjectsPackVisitor(RememberedObjects & memory, CGameState & gs)
		: memory(memory)
		, gs(gs)
	{}

	void visitRemoveObject(RemoveObject & pack) override { memory.expectChange(gs, pack.objectID); }
	void visitChangeObjPos(ChangeObjPos & pack) override { memory.expectChange(gs, pack.objid); }
	void visitNewStructures(NewStructures & pack) override { memory.expectChange(gs, pack.tid); }
	void visitRazeStructures(RazeStructures & pack) override { memory.expectChange(gs, pack.tid); }
	/// A freed prisoner is given away before the prison becomes a hero.
	void visitGiveHero(GiveHero & pack) override { memory.expectChange(gs, pack.id); }
	void visitSetObjectProperty(SetObjectProperty & pack) override
	{
		if(pack.what == ObjProperty::OWNER || pack.what == ObjProperty::ID)
			memory.expectChange(gs, pack.id);
	}
	void visitTryMoveHero(TryMoveHero & pack) override
	{
		if(const auto * hero = gs.getObjInstance(pack.id))
			uncover(hero->getOwner(), pack.fowRevealed);
	}
	void visitFoWChange(FoWChange & pack) override
	{
		if(pack.mode == ETileVisibility::REVEALED)
			uncover(pack.player, pack.tiles);
		else
			memory.landHidden = true;
	}
};

ObjectPicture::ObjectPicture(const CGObjectInstance & object)
	: type(object.ID)
	, subtype(object.subID)
	, anchor(object.anchorPos())
	, appearance(object.appearance)
	, owner(object.getOwner())
{
}

std::vector<int3> ObjectPicture::coveredTiles(const CGameState & gs) const
{
	std::vector<int3> result;
	const int width = appearance->getWidth();
	const int height = appearance->getHeight();
	for(int y = 0; y < height; ++y)
		for(int x = 0; x < width; ++x)
		{
			const int3 tile = anchor - int3(x, y, 0);
			if(appearance->isVisibleAt(x, y) && gs.getMap().isInTheMap(tile))
				result.push_back(tile);
		}
	return result;
}

RememberedObjects::RememberedObjects() = default;
RememberedObjects::~RememberedObjects() = default;

RememberedObjects::Picture RememberedObjects::livePicture(const CGameState & gs, ObjectInstanceID id)
{
	const auto * object = gs.getObjInstance(id);
	if(!object || object->ID == Obj::HERO || object->ID == Obj::BOAT)
		return std::nullopt;
	return ObjectPicture(*object);
}

bool RememberedObjects::isExplored(const CGameState & gs, TeamID team, const ObjectPicture & picture)
{
	const auto & explored = gs.teams.at(team).fogOfWarMap;
	return std::ranges::any_of(picture.coveredTiles(gs), [&](const int3 & tile) { return explored[tile] != 0; });
}

void RememberedObjects::start(CGameState & gs)
{
	firstRevision = ++lastRevision;
	const auto sameTeams = [&](const auto & kept)
	{
		return std::ranges::equal(kept, gs.teams, {}, [](const auto & entry) { return entry.first; }, [](const auto & entry) { return entry.first; });
	};
	if(!gs.sightWatch.conceals() || !sameTeams(maps))
		maps.clear();
	if(!gs.sightWatch.active() || !sameTeams(memories))
	{
		maps.clear(); // They read the memories.
		memories.clear();
	}
	if(gs.sightWatch.active())
		for(const auto & team : gs.teams)
		{
			auto & memory = memories[team.first];
			memory.records.clear();
			memory.revision = firstRevision;
			memory.mark(gs);
			if(!gs.sightWatch.conceals())
				continue;
			auto & map = maps[team.first];
			if(map)
				map->restart();
			else
				map = std::make_unique<RememberedMap>(gs, team.first, memory.records);
		}
	gs.getMap().followTiles(answers());
	pending.reset();
	uncovered.clear();
	landHidden = false;
	const bool checked = gs.sightWatch.active() && settings["newHorizons"]["sightWatchCheck"].Bool();
	check = checked ? std::make_shared<RememberedObjectsCheck>(gs) : nullptr;
}

void RememberedObjects::prepare(CGameState & gs, CPackForClient & pack)
{
	if(answers())
		gs.getMap().takeChangedTiles();
	pending.reset();
	uncovered.clear();
	landHidden = false;
	RememberedObjectsPackVisitor visitor(*this, gs);
	pack.visit(visitor);
}

void RememberedObjects::expectChange(CGameState & gs, ObjectInstanceID id)
{
	Change change;
	change.id = id;
	change.before = livePicture(gs, id);
	bool missed = false;
	if(change.before)
		for(const auto & team : gs.teams)
			if(isWatched(gs, team.first, *change.before))
				change.witnesses.insert(team.first);
			else
				missed |= isExplored(gs, team.first, *change.before);
	if(missed && answers())
		change.standIn = copyOf(gs, *gs.getObjInstance(id));
	pending = std::move(change);
}

void RememberedObjects::follow(CGameState & gs, CPackForClient & pack)
{
	// The number of a new object is known only after the pack.
	if(const auto * created = dynamic_cast<const NewObject *>(&pack))
	{
		pending.emplace();
		pending->id = created->newObject->id;
	}
	const auto before = lastRevision;
	if(pending)
		record(gs, *pending);

	std::set<TeamID> changed;
	for(auto & [team, memory] : memories)
	{
		if(pending || landHidden || sawMarkedTile(gs, team, memory))
		{
			recall(gs, team, memory);
			memory.mark(gs);
		}
		if(memory.revision > before)
			changed.insert(team);
	}
	pending.reset();
	if(answers())
		followMaps(gs, changed);

	if(!check)
		return;
	check->follow(gs, *this);
	if(const auto * turn = dynamic_cast<const PlayerStartsTurn *>(&pack))
		verify(gs, turn->player.toString());
}

void RememberedObjects::followMaps(CGameState & gs, const std::set<TeamID> & changed)
{
	const auto tiles = gs.getMap().takeChangedTiles();
	for(auto & [team, map] : maps)
	{
		if(landHidden)
			map->restart();
		else if(changed.contains(team))
			map->followRecords();
		auto view = gs.sightWatch.cameIntoView(team);
		vstd::concatenate(view, gs.sightWatch.wentOutOfView(team));
		if(const auto passing = uncovered.find(team); passing != uncovered.end())
			view.insert(view.end(), passing->second.begin(), passing->second.end());
		if(map->follow(tiles, view, landHidden || changed.contains(team)))
			memories.at(team).revision = ++lastRevision;
	}
}

size_t RememberedObjects::verify(const CGameState & gs, const std::string & when) const
{
	if(!check)
		return 0;
	size_t different = check->compare(gs, *this);
	for(const auto & team : maps)
		different += team.second->countErrors();
	size_t kept = 0;
	for(const auto & team : memories)
		kept += team.second.records.size();
	if(different)
		logGlobal->error("Remembered objects: %d differ from the full memory at %s", different, when);
	logGlobal->debug("Remembered objects: %s day %d, %d records, %d differences", when, gs.day, kept, different);
	return different;
}

void RememberedObjects::record(const CGameState & gs, const Change & change)
{
	const auto now = livePicture(gs, change.id);
	if(now == change.before)
		return;
	for(const auto & entry : gs.teams)
	{
		const TeamID team = entry.first;
		if(change.witnesses.contains(team))
			continue;
		const bool knownBefore = change.before && isExplored(gs, team, *change.before);
		if(!knownBefore && !(now && isExplored(gs, team, *now)))
			continue;
		const auto started = memories.find(team);
		if(started == memories.end())
			continue;
		auto & memory = started->second;
		auto & known = memory.records;
		memory.revision = ++lastRevision;
		const auto remembered = known.try_emplace(change.id, knownBefore ? Record{change.before, change.standIn} : Record{}).first;
		// The change may undo an older one, or remove what the team never knew of.
		if(remembered->second.picture == now)
			known.erase(remembered);
	}
}

void RememberedObjects::Memory::mark(const CGameState & gs)
{
	const int3 size(gs.getMap().width, gs.getMap().height, gs.getMap().levels());
	if(marks.size() != size)
		marks = MapTilesStorage<uint8_t>(size);
	for(const auto & tile : markedTiles)
		marks[tile] = 0;
	markedTiles.clear();
	for(const auto & [id, remembered] : records)
		for(const auto & picture : {remembered.picture, livePicture(gs, id)})
			if(picture)
				vstd::concatenate(markedTiles, picture->coveredTiles(gs));
	for(const auto & tile : markedTiles)
		marks[tile] = 1;
}

bool RememberedObjects::sawMarkedTile(const CGameState & gs, TeamID team, const Memory & memory) const
{
	if(memory.records.empty())
		return false;
	const auto marked = [&](const int3 & tile) { return memory.isMarked(tile); };
	const auto passing = uncovered.find(team);
	return (passing != uncovered.end() && std::ranges::any_of(passing->second, marked))
		|| std::ranges::any_of(gs.sightWatch.cameIntoView(team), marked);
}

void RememberedObjects::recall(const CGameState & gs, TeamID team, Memory & memory)
{
	auto & known = memory.records;
	const auto forget = [&](Record & record)
	{
		record = {};
		memory.revision = ++lastRevision;
	};
	for(auto entry = known.begin(); entry != known.end();)
	{
		const auto now = livePicture(gs, entry->first);
		const auto & remembered = entry->second.picture;
		const bool placeSeen = remembered && isGlimpsed(gs, team, *remembered);
		if((now && isGlimpsed(gs, team, *now)) || (placeSeen && !now))
		{
			memory.revision = ++lastRevision;
			entry = known.erase(entry);
			continue;
		}
		if(placeSeen)
			forget(entry->second); // It is somewhere else now, which the team cannot know.
		if(landHidden)
		{
			// Land that is black again is forgotten, and an unknown object on it needs no record.
			if(remembered && !isExplored(gs, team, *remembered))
				forget(entry->second);
			if(!remembered && !(now && isExplored(gs, team, *now)))
			{
				memory.revision = ++lastRevision;
				entry = known.erase(entry);
				continue;
			}
		}
		++entry;
	}
}

bool RememberedObjects::isWatched(const CGameState & gs, TeamID team, const ObjectPicture & picture)
{
	return std::ranges::any_of(picture.coveredTiles(gs), [&](const int3 & tile) { return gs.sightWatch.isSeenNow(gs, team, tile); });
}

bool RememberedObjects::isGlimpsed(const CGameState & gs, TeamID team, const ObjectPicture & picture) const
{
	if(isWatched(gs, team, picture))
		return true;
	const auto passing = uncovered.find(team);
	return passing != uncovered.end()
		&& std::ranges::any_of(picture.coveredTiles(gs), [&](const int3 & tile) { return passing->second.contains(tile); });
}

uint64_t RememberedObjects::getRevision(TeamID team) const
{
	const auto known = memories.find(team);
	return known == memories.end() ? firstRevision : known->second.revision;
}

const RememberedObjects::Records & RememberedObjects::differences(TeamID team) const
{
	static const Records none;
	const auto known = memories.find(team);
	return known == memories.end() ? none : known->second.records;
}
