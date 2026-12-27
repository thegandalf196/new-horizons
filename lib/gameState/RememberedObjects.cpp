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
#include "../networkPacks/CaravanPacks.h"
#include "../networkPacks/PacksForClient.h"
#include "../serializer/CMemorySerializer.h"

namespace
{
std::shared_ptr<const CGObjectInstance> copyOf(CGameState & gs, const CGObjectInstance & object)
{
	auto copy = CMemorySerializer::deepCopyShared(object, &gs);
	if(auto * town = dynamic_cast<CGTownInstance *>(copy.get()))
		town->forgetHeroes(static_cast<const CGTownInstance &>(object));
	return copy;
}

/// They are gone when out of sight, or they grow and move by rules that everybody knows.
bool hasNoSecrets(const CGObjectInstance & object)
{
	return object.ID == Obj::HERO || object.ID == Obj::BOAT || object.ID == Obj::MONSTER;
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

	void actOrRenewal(ObjectInstanceID id)
	{
		if(gs.actingPlayers.empty())
			memory.expectRenewal(gs, id);
		else
			memory.expectAct(gs, id);
	}

public:
	RememberedObjectsPackVisitor(RememberedObjects & memory, CGameState & gs)
		: memory(memory)
		, gs(gs)
	{}

	void visitChangeStackCount(ChangeStackCount & pack) override { memory.expectAct(gs, pack.army); }
	void visitSetStackType(SetStackType & pack) override { memory.expectAct(gs, pack.army); }
	void visitEraseStack(EraseStack & pack) override { memory.expectAct(gs, pack.army); }
	void visitInsertNewStack(InsertNewStack & pack) override { memory.expectAct(gs, pack.army); }
	void visitGiveStackExperience(GiveStackExperience & pack) override { memory.expectAct(gs, pack.id); }
	void visitSwapStacks(SwapStacks & pack) override
	{
		memory.expectAct(gs, pack.srcArmy);
		memory.expectAct(gs, pack.dstArmy);
	}
	void visitRebalanceStacks(RebalanceStacks & pack) override
	{
		memory.expectAct(gs, pack.srcArmy);
		memory.expectAct(gs, pack.dstArmy);
	}
	void visitBulkRebalanceStacks(BulkRebalanceStacks & pack) override
	{
		for(auto & move : pack.moves)
			visitRebalanceStacks(move);
	}
	void visitSetAvailableCreatures(SetAvailableCreatures & pack) override { memory.expectAct(gs, pack.tid); }
	/// The towns it serves are remembered anyway.
	void visitCaravanUpdate(CaravanUpdate & pack) override
	{
		for(const auto & order : pack.purchases)
			memory.expectAct(gs, order.dwelling);
	}
	void visitSetAvailableArtifacts(SetAvailableArtifacts & pack) override { actOrRenewal(pack.id); }
	void visitSetMerchantReservation(SetMerchantReservation & pack) override { actOrRenewal(pack.town); }
	void visitSetRewardableConfiguration(SetRewardableConfiguration & pack) override { actOrRenewal(pack.objectID); }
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
		else if(pack.what == ObjProperty::REWARD_CLEARED || pack.what == ObjProperty::NEW_HORIZONS_WEEKLY_PAYMENT)
			actOrRenewal(pack.id);
		else
			memory.expectAct(gs, pack.id);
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
	auto kept = std::exchange(loaded, {});
	pending.reset();
	uncovered.clear();
	landHidden = false;
	const auto sameTeams = [&](const auto & existing)
	{
		return std::ranges::equal(existing, gs.teams, {}, [](const auto & entry) { return entry.first; }, [](const auto & entry) { return entry.first; });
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
			memory.standIns.clear();
			memory.revision = firstRevision;
			if(const auto saved = kept.find(team.first); saved != kept.end())
				takeOver(gs, team.first, memory, std::move(saved->second));
			memory.mark(gs);
			if(!gs.sightWatch.conceals())
				continue;
			auto & map = maps[team.first];
			if(map)
				map->restart();
			else
				map = std::make_unique<RememberedMap>(gs, team.first, memory.records, memory.standIns);
		}
	retired.clear();
	gs.getMap().followTiles(answers());
	if(answers())
		for(auto & [team, memory] : memories)
		{
			keepTowns(gs, team);
			memory.mark(gs);
		}
	const bool checked = gs.sightWatch.active() && settings["newHorizons"]["sightWatchCheck"].Bool();
	check = checked ? std::make_shared<RememberedObjectsCheck>(gs, *this) : nullptr;
}

void RememberedObjects::takeOver(const CGameState & gs, TeamID team, Memory & memory, Kept && kept)
{
	memory.records = std::move(kept.records);
	if(gs.sightWatch.conceals())
	{
		memory.standIns = std::move(kept.standIns);
		// A game saved while nobody was answered from memory has no copies to answer with.
		std::erase_if(memory.records, [&](const auto & entry) { return entry.second && !memory.standIns.contains(entry.first); });
	}
	recall(gs, team, memory);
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
	if(change.before)
		for(const auto & team : gs.teams)
			if(isWatched(gs, team.first, *change.before))
				change.witnesses.insert(team.first);
	keepStandIns(gs, id);
	pending = std::move(change);
}

void RememberedObjects::expectAct(CGameState & gs, ObjectInstanceID id)
{
	const auto * object = answers() ? gs.getObjInstance(id) : nullptr;
	if(!object || hasNoSecrets(*object) || (gs.actingPlayers.empty() && !object->getOwner().isValidPlayer()))
		return;
	keepStandIns(gs, id);
}

void RememberedObjects::expectRenewal(const CGameState & gs, ObjectInstanceID id)
{
	const auto * object = answers() ? gs.getObjInstance(id) : nullptr;
	if(!object || object->ID == Obj::TOWN)
		return;
	for(auto & [team, memory] : memories)
		if(const auto kept = memory.standIns.find(id); kept != memory.standIns.end() && !memory.records.contains(id))
		{
			retired.emplace_back(gs.day, kept->second);
			memory.standIns.erase(kept);
			memory.revision = ++lastRevision;
			memory.unmarked = true;
		}
}

void RememberedObjects::keepStandIns(CGameState & gs, ObjectInstanceID id)
{
	const auto picture = answers() ? livePicture(gs, id) : std::nullopt;
	if(!picture)
		return;
	std::shared_ptr<const CGObjectInstance> copy;
	for(auto & [team, memory] : memories)
	{
		if(memory.standIns.contains(id) || memory.records.contains(id) || !isExplored(gs, team, *picture) || isWatched(gs, team, *picture))
			continue;
		if(!copy)
			copy = copyOf(gs, *gs.getObjInstance(id));
		memory.standIns.emplace(id, copy);
		memory.unmarked = true;
	}
}

void RememberedObjects::keepTowns(CGameState & gs, TeamID team)
{
	for(const auto & id : gs.getMap().getAllTowns())
	{
		const auto owner = gs.players.find(gs.getTown(id)->getOwner());
		if(owner != gs.players.end() && owner->second.team != team && !memories.at(team).standIns.contains(id))
			keepStandIns(gs, id);
	}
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
		if(pending || landHidden || memory.unmarked || sawMarkedTile(gs, team, memory))
		{
			recall(gs, team, memory);
			memory.mark(gs);
		}
		if(answers() && (landHidden || uncovered.contains(team) || !gs.sightWatch.wentOutOfView(team).empty()))
		{
			keepTowns(gs, team);
			if(memory.unmarked)
				memory.mark(gs);
		}
		if(memory.revision > before)
			changed.insert(team);
	}
	pending.reset();
	if(answers())
		followMaps(gs, changed);
	if(dynamic_cast<const NewTurn *>(&pack))
		std::erase_if(retired, [&](const auto & copy) { return copy.first + 1 < static_cast<int>(gs.day); });

	if(!check)
		return;
	check->follow(gs, *this);
	if(answers())
		check->followContents(gs, pack);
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
	for(const auto & [id, copy] : standIns)
		if(const auto picture = records.contains(id) ? std::nullopt : livePicture(gs, id))
			vstd::concatenate(markedTiles, picture->coveredTiles(gs));
	unmarked = false;
	for(const auto & tile : markedTiles)
		marks[tile] = 1;
}

bool RememberedObjects::sawMarkedTile(const CGameState & gs, TeamID team, const Memory & memory) const
{
	if(memory.records.empty() && memory.standIns.empty())
		return false;
	const auto marked = [&](const int3 & tile) { return memory.isMarked(tile); };
	const auto passing = uncovered.find(team);
	return (passing != uncovered.end() && std::ranges::any_of(passing->second, marked))
		|| std::ranges::any_of(gs.sightWatch.cameIntoView(team), marked);
}

void RememberedObjects::recall(const CGameState & gs, TeamID team, Memory & memory)
{
	auto & known = memory.records;
	const auto forget = [&](Picture & record)
	{
		record.reset();
		memory.revision = ++lastRevision;
	};
	for(auto entry = known.begin(); entry != known.end();)
	{
		const auto now = livePicture(gs, entry->first);
		const auto & remembered = entry->second;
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
	recallStandIns(gs, team, memory);
}

void RememberedObjects::recallStandIns(const CGameState & gs, TeamID team, Memory & memory)
{
	std::erase_if(memory.standIns, [&](const auto & entry)
	{
		const auto record = memory.records.find(entry.first);
		bool ends = record != memory.records.end() && !record->second;
		if(record == memory.records.end())
		{
			const auto now = livePicture(gs, entry.first);
			ends = !now || isGlimpsed(gs, team, *now) || !isExplored(gs, team, *now);
		}
		if(ends)
		{
			retired.emplace_back(gs.day, entry.second);
			memory.revision = ++lastRevision;
		}
		return ends;
	});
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

const RememberedObjects::StandIns & RememberedObjects::standIns(TeamID team) const
{
	static const StandIns none;
	const auto known = memories.find(team);
	return known == memories.end() ? none : known->second.standIns;
}
