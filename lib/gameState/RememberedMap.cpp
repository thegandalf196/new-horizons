/*
 * RememberedMap.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "RememberedMap.h"

#include "CGameState.h"
#include "../TerrainHandler.h"
#include "../mapObjects/CGObjectInstance.h"
#include "../mapping/CMap.h"
#include "../mapping/GuardRules.h"

namespace
{
constexpr size_t MAX_RETIRED = 512; ///< tiles kept for searches before they are told to begin anew

bool movesFreely(const CGObjectInstance & object)
{
	return object.ID == Obj::HERO || object.ID == Obj::BOAT;
}

/// Every tile that the object may block or be visited on.
void addPlace(const CMap & map, const CGObjectInstance & object, std::vector<int3> & tiles)
{
	for(int x = 0; x < object.getWidth(); ++x)
		for(int y = 0; y < object.getHeight(); ++y)
			if(const int3 tile = object.anchorPos() - int3(x, y, 0); map.isInTheMap(tile))
				tiles.push_back(tile);
}

/// A hero in a garrison or a boat with somebody aboard is an object of the map, but stands on no tile.
bool standsOnMap(const CMap & map, const CGObjectInstance & object)
{
	const auto tile = object.visitablePos();
	return map.isInTheMap(tile) && vstd::contains(map.getTile(tile).visitableObjects, object.id);
}
}

/// What the rule of guards asks a map.
struct RememberedMap::Known
{
	const RememberedMap & map;

	bool isInTheMap(const int3 & tile) const { return map.gs.getMap().isInTheMap(tile); }
	const TerrainTile & getTile(const int3 & tile) const { return *map.getTileUnchecked(tile); }
	const CGObjectInstance * getObject(ObjectInstanceID id) const { return map.getObjInstance(id); }
};

RememberedMap::RememberedMap(CGameState & gs, TeamID team, const RememberedObjects::Records & records, const RememberedObjects::StandIns & standIns)
	: gs(gs)
	, team(team)
	, records(records)
	, standIns(standIns)
{
	restart();
}

RememberedMap::~RememberedMap() = default;

const TerrainTile * RememberedMap::getTileUnchecked(int3 tile) const
{
	const auto & map = gs.getMap();
	if(!map.isInTheMap(tile))
		return nullptr;
	return patched[tile] ? &patches.at(tile).tile : &map.getTile(tile);
}

const TerrainTile * RememberedMap::getTile(int3 tile, bool verbose) const
{
	return getTileUnchecked(tile);
}

const CGObjectInstance * RememberedMap::getObjInstance(ObjectInstanceID id) const
{
	if(const auto * copy = lastSeen(id))
		return copy;
	return records.contains(id) || hidden.contains(id) ? nullptr : gs.getObjInstance(id);
}

const CGObjectInstance * RememberedMap::lastSeen(ObjectInstanceID id) const
{
	const auto copy = standIns.find(id);
	return copy == standIns.end() ? nullptr : copy->second.get();
}

const CGObjectInstance * RememberedMap::getObj(ObjectInstanceID id, bool verbose) const
{
	return id.hasValue() ? getObjInstance(id) : nullptr;
}

std::vector<const CGObjectInstance *> RememberedMap::getObjects() const
{
	std::vector<const CGObjectInstance *> result;
	const auto & map = gs.getMap();
	for(const auto * object : map.getObjects())
		if(const auto * known = getObjInstance(object->id))
			result.push_back(known);
	const auto present = result.size();
	for(const auto & [id, copy] : standIns)
		if(!map.getObject(id))
			result.push_back(copy.get());
	if(result.size() != present)
		std::ranges::sort(result, {}, [](const CGObjectInstance * object) { return object->id; });
	return result;
}

int3 RememberedMap::guardingCreaturePosition(int3 tile) const
{
	if(!gs.getMap().isInTheMap(tile))
		return int3(-1, -1, -1);
	return nearGuardChange[tile] ? guardRules::guardPosition(Known{*this}, tile) : gs.getMap().guardingCreaturePositions[tile];
}

std::vector<const CGObjectInstance *> RememberedMap::getGuardingCreatures(int3 tile) const
{
	if(!gs.getMap().isInTheMap(tile))
		return {};
	return nearGuardChange[tile] ? guardRules::guards(Known{*this}, tile) : gs.guardingCreatures(tile);
}

bool RememberedMap::isTileGuardedUnchecked(int3 tile) const
{
	return !getGuardingCreatures(tile).empty();
}

bool RememberedMap::checkForVisitableDir(const int3 & src, const int3 & dst) const
{
	return guardRules::visitableFrom(Known{*this}, src, *getTileUnchecked(dst), dst);
}

std::vector<int3> RememberedMap::getHoles() const
{
	std::vector<int3> result;
	for(const auto * object : getObjects())
		if(object->ID == Obj::HOLE)
			result.push_back(object->anchorPos());
	return result;
}

EDiggingStatus RememberedMap::getTileDigStatus(int3 tile, bool verbose) const
{
	const auto * known = getTileUnchecked(tile);
	if(!known)
		return EDiggingStatus::UNKNOWN;
	return vstd::contains(getHoles(), tile) ? EDiggingStatus::TILE_OCCUPIED : known->getDiggingStatus();
}

bool RememberedMap::isHidden(const CGObjectInstance & object) const
{
	return gs.sightWatch.conceals(gs, object, object.visitablePos(), team);
}

std::optional<RememberedMap::Patch> RememberedMap::compare(const int3 & tile) const
{
	const auto & live = gs.getMap().getTile(tile);
	const bool rememberedHere = remembered[tile] != 0;
	const auto known = [&](ObjectInstanceID id) { return !hidden.contains(id) && !records.contains(id); };
	if(!rememberedHere && std::ranges::all_of(live.visitableObjects, known) && std::ranges::all_of(live.blockingObjects, known))
		return std::nullopt;

	Patch result{live};
	const auto rewrite = [&](std::vector<ObjectInstanceID> & ids, const auto & covers)
	{
		const auto before = ids;
		std::erase_if(ids, [&](ObjectInstanceID id)
		{
			if(hidden.contains(id))
				return true;
			const auto * copy = lastSeen(id);
			return records.contains(id) && (!copy || !covers(*copy));
		});
		// Objects that are gone from here lie below any hero or boat.
		const auto top = std::ranges::find_if(ids, [&](ObjectInstanceID id) { return movesFreely(*getObjInstance(id)); });
		std::vector<ObjectInstanceID> gone;
		if(rememberedHere)
			for(const auto & [id, record] : records)
				if(const auto * copy = lastSeen(id); copy && covers(*copy) && !vstd::contains(ids, id))
					gone.push_back(id);
		ids.insert(top, gone.begin(), gone.end());
		if(ids == before)
			return false;
		result.guards |= !gone.empty() || std::ranges::any_of(before, [&](ObjectInstanceID id) { return records.contains(id); });
		return true;
	};
	const bool visits = rewrite(result.tile.visitableObjects, [&](const CGObjectInstance & object) { return object.visitableAt(tile); });
	const bool blocks = rewrite(result.tile.blockingObjects, [&](const CGObjectInstance & object) { return object.blockingAt(tile); });
	return visits || blocks ? std::make_optional(std::move(result)) : std::nullopt;
}

void RememberedMap::markGuards(const int3 & tile, int change)
{
	for(int dx = -1; dx <= 1; ++dx)
		for(int dy = -1; dy <= 1; ++dy)
			if(const int3 near = tile + int3(dx, dy, 0); gs.getMap().isInTheMap(near))
				nearGuardChange[near] = static_cast<uint8_t>(nearGuardChange[near] + change);
}

void RememberedMap::refresh(const int3 & tile)
{
	auto fresh = compare(tile);
	const auto known = patches.find(tile);
	const bool had = known != patches.end();
	const bool guardsBefore = had && known->second.guards;
	const bool guardsNow = fresh && fresh->guards;
	if(guardsBefore != guardsNow)
		markGuards(tile, guardsNow ? 1 : -1);
	if(!fresh)
	{
		if(had)
			retired.push_back(patches.extract(known));
		patched[tile] = 0;
		return;
	}
	patched[tile] = 1;
	if(had)
		known->second = std::move(*fresh); // The tile stays where it is, for a search that holds it.
	else
		patches.emplace(tile, std::move(*fresh));
}

void RememberedMap::restart()
{
	const auto & map = gs.getMap();
	const int3 size(map.width, map.height, map.levels());
	patches.clear();
	retired.clear();
	hidden.clear();
	rememberedTiles.clear();
	for(auto * marks : {&patched, &nearGuardChange, &remembered})
		*marks = MapTilesStorage<uint8_t>(size);

	std::vector<int3> places;
	for(const auto * object : map.getObjects())
		if(movesFreely(*object) && standsOnMap(map, *object) && isHidden(*object))
		{
			hidden.insert(object->id);
			addPlace(map, *object, places);
		}
	followRecords();
	for(const auto & tile : places)
		refresh(tile);
}

void RememberedMap::followRecords()
{
	const auto & map = gs.getMap();
	auto places = std::move(rememberedTiles);
	rememberedTiles.clear();
	for(const auto & tile : places)
		remembered[tile] = 0;
	// Where an object is now, a team with a record of it sees nothing of it.
	for(const auto & [tile, patch] : patches)
		if(patch.guards)
			places.push_back(tile);
	for(const auto & [id, record] : records)
	{
		if(const auto * copy = lastSeen(id))
			addPlace(map, *copy, rememberedTiles);
		if(const auto * live = map.getObject(id))
			addPlace(map, *live, places);
	}
	for(const auto & tile : rememberedTiles)
		remembered[tile] = 1;
	for(const auto * tiles : {&places, &rememberedTiles})
		for(const auto & tile : *tiles)
			refresh(tile);
}

bool RememberedMap::follow(const std::vector<int3> & changed, const std::vector<int3> & seenOrLost, bool alreadyDifferent)
{
	const auto & map = gs.getMap();
	std::vector<int3> places;
	bool different = alreadyDifferent || retired.size() >= MAX_RETIRED;
	const auto look = [&](const int3 & tile)
	{
		for(const auto id : map.getTile(tile).visitableObjects)
		{
			const auto * object = map.getObject(id);
			if(!movesFreely(*object) || isHidden(*object) == hidden.contains(id))
				continue;
			if(!hidden.erase(id))
				hidden.insert(id);
			addPlace(map, *object, places);
			different = true;
		}
	};
	if(!changed.empty())
		std::erase_if(hidden, [&](ObjectInstanceID id)
		{
			const auto * object = map.getObject(id);
			return !object || !standsOnMap(map, *object);
		});
	for(const auto * tiles : {&changed, &seenOrLost})
		for(const auto & tile : *tiles)
			look(tile);
	for(const auto * tiles : {&changed, &std::as_const(places)})
		for(const auto & tile : *tiles)
			refresh(tile);
	if(different)
		retired.clear();
	return different;
}

size_t RememberedMap::countErrors() const
{
	const RememberedMap fresh(gs, team, records, standIns);
	size_t errors = 0;
	const auto complain = [&](const std::string & what)
	{
		++errors;
		logGlobal->error("Remembered map of team %d: %s", team.getNum(), what);
	};
	for(const auto id : fresh.hidden)
		if(!hidden.contains(id))
			complain("object " + std::to_string(id.getNum()) + " should be out of sight");
	for(const auto id : hidden)
		if(!fresh.hidden.contains(id))
			complain("object " + std::to_string(id.getNum()) + " should not be out of sight");
	for(const auto & [tile, patch] : fresh.patches)
	{
		const auto known = patches.find(tile);
		if(known == patches.end() || known->second.guards != patch.guards || !known->second.sameObjects(patch))
			complain("tile " + tile.toString() + " is known otherwise than it should be");
	}
	for(const auto & [tile, patch] : patches)
		if(!fresh.patches.contains(tile))
			complain("tile " + tile.toString() + " should be known as it is");
	if(!std::equal(nearGuardChange.begin(), nearGuardChange.end(), fresh.nearGuardChange.begin(), fresh.nearGuardChange.end()))
		complain("the marks of changed guards are wrong");
	return errors;
}
