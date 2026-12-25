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
#include "RememberedObjectsCheck.h"
#include "../CConfigHandler.h"
#include "../CPlayerState.h"
#include "../mapObjects/CGObjectInstance.h"
#include "../mapObjects/ObjectTemplate.h"
#include "../mapping/CMap.h"
#include "../networkPacks/NetPackVisitor.h"
#include "../networkPacks/PacksForClient.h"

/// Finds the object whose picture a pack changes, and the land it uncovers.
class RememberedObjectsPackVisitor final : public ICPackVisitor
{
	RememberedObjects & memory;
	const CGameState & gs;

	void uncover(PlayerColor player, const FowTilesType & tiles)
	{
		const auto state = gs.players.find(player);
		if(state != gs.players.end())
			memory.uncovered[state->second.team].insert(tiles.begin(), tiles.end());
	}

public:
	RememberedObjectsPackVisitor(RememberedObjects & memory, const CGameState & gs)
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

RememberedObjects::Record RememberedObjects::livePicture(const CGameState & gs, ObjectInstanceID id)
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

void RememberedObjects::start(const CGameState & gs)
{
	memories.clear();
	firstRevision = ++lastRevision;
	pending.reset();
	uncovered.clear();
	landHidden = false;
	const bool checked = gs.sightWatch.active() && settings["newHorizons"]["sightWatchCheck"].Bool();
	check = checked ? std::make_shared<RememberedObjectsCheck>(gs) : nullptr;
}

void RememberedObjects::prepare(const CGameState & gs, CPackForClient & pack)
{
	pending.reset();
	uncovered.clear();
	landHidden = false;
	RememberedObjectsPackVisitor visitor(*this, gs);
	pack.visit(visitor);
}

void RememberedObjects::expectChange(const CGameState & gs, ObjectInstanceID id)
{
	Change change;
	change.id = id;
	change.before = livePicture(gs, id);
	if(change.before)
		for(const auto & team : gs.teams)
			if(isWatched(gs, team.first, *change.before))
				change.witnesses.insert(team.first);
	pending = std::move(change);
}

void RememberedObjects::follow(const CGameState & gs, CPackForClient & pack)
{
	// The number of a new object is known only after the pack.
	if(const auto * created = dynamic_cast<const NewObject *>(&pack))
	{
		pending.emplace();
		pending->id = created->newObject->id;
	}
	if(pending)
		record(gs, *pending);

	for(auto & [team, memory] : memories)
		if(pending || landHidden || sawMarkedTile(gs, team, memory))
		{
			recall(gs, team, memory);
			memory.mark(gs);
		}
	pending.reset();

	if(!check)
		return;
	check->follow(gs, *this);
	if(const auto * turn = dynamic_cast<const PlayerStartsTurn *>(&pack))
		verify(gs, turn->player.toString());
}

size_t RememberedObjects::verify(const CGameState & gs, const std::string & when) const
{
	if(!check)
		return 0;
	const size_t different = check->compare(gs, *this);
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
		auto & memory = memories[team];
		auto & known = memory.records;
		memory.revision = ++lastRevision;
		const auto remembered = known.try_emplace(change.id, knownBefore ? change.before : std::nullopt).first;
		// The change may undo an older one, or remove what the team never knew of.
		if(remembered->second == now)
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
		for(const auto & picture : {remembered, livePicture(gs, id)})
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
		record.reset();
		memory.revision = ++lastRevision;
	};
	for(auto entry = known.begin(); entry != known.end();)
	{
		const auto now = livePicture(gs, entry->first);
		const bool placeSeen = entry->second && isGlimpsed(gs, team, *entry->second);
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
			if(entry->second && !isExplored(gs, team, *entry->second))
				forget(entry->second);
			if(!entry->second && !(now && isExplored(gs, team, *now)))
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
