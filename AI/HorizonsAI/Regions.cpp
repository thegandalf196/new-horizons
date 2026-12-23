/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Regions.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/army/CArmedInstance.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapping/TerrainTile.h"
#include <deque>

namespace horizons
{
KnownMap::KnownMap(const int3 & extent, Tile fill)
	: size(extent), tiles(static_cast<size_t>(extent.x) * extent.y * extent.z, fill), ground(tiles.size(), Ground::PLAIN)
{
}

bool KnownMap::contains(const int3 & tile) const
{
	return tile.x >= 0 && tile.y >= 0 && tile.z >= 0 && tile.x < size.x && tile.y < size.y && tile.z < size.z;
}

size_t KnownMap::index(const int3 & tile) const
{
	return (static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x;
}

namespace
{
constexpr int unassigned = -1;

void connect(Regions::Area & from, int to)
{
	if(!vstd::contains(from.neighbours, to))
		from.neighbours.push_back(to);
}

/// A hostile garrison or a lock the player has not opened. Wandering guards hold more than their
/// own tile and are read from the engine's guard map instead.
bool closesItsTile(const CGObjectInstance & object, PlayerColor player)
{
	switch(object.ID.toEnum())
	{
	case Obj::GARRISON: case Obj::GARRISON2:
		return static_cast<const CArmedInstance &>(object).stacksCount() && !object.passableFor(player);
	case Obj::BORDERGUARD: case Obj::BORDER_GATE: case Obj::QUEST_GUARD:
		return !object.passableFor(player);
	default:
		return false;
	}
}
}

namespace
{
KnownMap::Ground groundOf(const TerrainTile & tile)
{
	constexpr int plainCost = 100;
	return tile.hasRoad() ? KnownMap::Ground::ROAD : tile.getTerrainID() == ETerrainId::SAND ? KnownMap::Ground::SAND
		: tile.getTerrain()->moveCost > plainCost ? KnownMap::Ground::ROUGH : KnownMap::Ground::PLAIN;
}
}

KnownMap readKnownMap(CCallback & cb)
{
	KnownMap known(cb.getMapSize());
	const auto player = *cb.getPlayerID();
	std::map<int3,size_t> holders;
	const auto hold = [&](const int3 & holder, ObjectInstanceID object, const int3 & tile)
	{
		const auto [entry, fresh] = holders.try_emplace(holder, known.blockers.size());
		if(fresh)
			known.blockers.push_back({object, {}});
		known.blockers[entry->second].tiles.push_back(tile);
	};
	const auto visible = cb.getAllVisitableObjs();
	std::map<int3,ObjectInstanceID> monsters;
	std::set<int3> closed;
	for(const auto * object : visible)
	{
		const auto pos = object->visitablePos();
		if(object->ID == Obj::MONSTER)
			monsters.emplace(pos, object->id);
		else if(cb.isVisible(pos) && closesItsTile(*object, player) && closed.insert(pos).second)
			hold(pos, object->id, pos);
	}
	int3 pos;
	for(pos.z = 0; pos.z < known.size.z; ++pos.z)
		for(pos.y = 0; pos.y < known.size.y; ++pos.y)
			for(pos.x = 0; pos.x < known.size.x; ++pos.x)
			{
				const auto * tile = cb.isVisible(pos) ? cb.getTile(pos, false) : nullptr;
				if(!tile)
					continue;
				auto & kind = known.tiles[known.index(pos)];
				const bool free = tile->entrableTerrain() && (tile->visitable() || !tile->blocked());
				kind = !free ? KnownMap::Tile::SOLID : tile->isLand() ? KnownMap::Tile::OPEN : KnownMap::Tile::WATER;
				if(kind == KnownMap::Tile::OPEN)
					known.ground[known.index(pos)] = groundOf(*tile);
				if(kind != KnownMap::Tile::OPEN || closed.contains(pos))
					continue;
				const auto guard = cb.guardingCreaturePosition(pos);
				if(!guard.isValid())
					continue;
				if(const auto seen = monsters.find(guard); seen != monsters.end())
					hold(guard, seen->second, pos);
				else
					kind = KnownMap::Tile::HIDDEN; // Its guard stands in the fog: nothing is known about passing it.
			}
	for(const auto * object : visible)
	{
		const auto * gate = dynamic_cast<const CGTeleport *>(object);
		if(!gate || !gate->isEntrance())
			continue;
		for(const auto id : cb.getTeleportChannelExits(gate->channel, player))
			if(const auto * exit = id == object->id ? nullptr : cb.getObj(id, false))
				known.passages.emplace_back(object->visitablePos(), exit->visitablePos());
	}
	return known;
}

Regions::Regions(const KnownMap & map, const std::vector<int3> & starts)
	: size(map.size), areaOf(map.tiles.size(), unassigned)
{
	const auto open = [&](const int3 & tile) { return map.contains(tile) && map.tiles[map.index(tile)] == KnownMap::Tile::OPEN; };
	for(const auto & blocker : map.blockers)
	{
		const int area = static_cast<int>(all.size());
		all.push_back({});
		all.back().blocker = blocker.object;
		// A tile two blockers hold goes to the first; the second still borders it.
		for(const auto & tile : blocker.tiles)
			if(open(tile) && areaOf[map.index(tile)] == unassigned)
				areaOf[map.index(tile)] = area;
	}
	const int blockers = static_cast<int>(all.size());
	const auto directions = int3::getDirs();
	int3 seed;
	for(seed.z = 0; seed.z < size.z; ++seed.z)
		for(seed.y = 0; seed.y < size.y; ++seed.y)
			for(seed.x = 0; seed.x < size.x; ++seed.x)
			{
				if(!open(seed) || areaOf[map.index(seed)] != unassigned)
					continue;
				const int area = static_cast<int>(all.size());
				all.push_back({});
				std::vector<int3> pending{seed};
				areaOf[map.index(seed)] = area;
				while(!pending.empty())
				{
					const auto tile = pending.back();
					pending.pop_back();
					for(const auto & direction : directions)
					{
						const int3 next = tile + direction;
						if(!open(next))
							continue;
						auto & owner = areaOf[map.index(next)];
						if(owner == unassigned)
						{
							owner = area;
							pending.push_back(next);
						}
						else if(owner < blockers)
						{
							connect(all[area], owner);
							connect(all[owner], area);
						}
					}
				}
			}
	int3 tile;
	for(tile.z = 0; tile.z < size.z; ++tile.z)
		for(tile.y = 0; tile.y < size.y; ++tile.y)
			for(tile.x = 0; tile.x < size.x; ++tile.x)
			{
				const int area = areaAt(tile);
				if(area == unassigned)
					continue;
				bool edge = false;
				for(const auto & direction : directions)
				{
					const int3 next = tile + direction;
					if(!map.contains(next))
						continue;
					edge = edge || map.tiles[map.index(next)] == KnownMap::Tile::HIDDEN;
					// Two blockers side by side: one is the way to the other.
					if(const int other = areaAt(next); area < blockers && other != unassigned && other != area)
						connect(all[area], other);
				}
				all[area].frontier += edge ? 1 : 0;
			}
	for(const auto & [from, to] : map.passages)
	{
		const int entrance = areaAt(from);
		const int exit = areaAt(to);
		if(entrance != unassigned && exit != unassigned && entrance != exit)
			connect(all[entrance], exit);
	}
	const auto reached = walkable(starts);
	for(size_t area = 0; area < all.size(); ++area)
		all[area].reached = reached[area];
}

std::vector<bool> Regions::walkable(const std::vector<int3> & starts) const
{
	std::vector<bool> result(all.size());
	std::vector<int> pending;
	const auto reach = [&](int area)
	{
		if(area == unassigned || result[area] || all[area].blocker != ObjectInstanceID::NONE)
			return;
		result[area] = true;
		pending.push_back(area);
	};
	for(const auto & start : starts)
		reach(areaAt(start));
	while(!pending.empty())
	{
		const int area = pending.back();
		pending.pop_back();
		for(const int next : all[area].neighbours)
			reach(next);
	}
	return result;
}

int Regions::areaAt(const int3 & tile) const
{
	if(tile.x < 0 || tile.y < 0 || tile.z < 0 || tile.x >= size.x || tile.y >= size.y || tile.z >= size.z)
		return unassigned;
	return areaOf[(static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x];
}

std::vector<int> Regions::exits() const
{
	std::vector<int> result;
	for(const auto & area : all)
		if(area.reached)
			for(const int next : area.neighbours)
				if(all[next].blocker != ObjectInstanceID::NONE && !vstd::contains(result, next))
					result.push_back(next);
	std::ranges::sort(result);
	return result;
}

std::vector<Regions::Beyond> Regions::beyond(int exit) const
{
	std::vector<bool> known(all.size());
	for(size_t area = 0; area < all.size(); ++area)
		known[area] = all[area].reached;
	return opened({exit}, known, [](ObjectInstanceID) { return true; });
}

std::vector<Regions::Beyond> Regions::opened(const std::set<int> & from, const std::vector<bool> & known,
	const std::function<bool(ObjectInstanceID)> & passable) const
{
	std::vector<Beyond> result;
	auto seen = known;
	// Areas are taken in order of the blockers before them, so each is met on its easiest way first.
	std::deque<Beyond> pending;
	for(const int area : from)
	{
		seen[area] = true;
		result.push_back({area, 0});
		pending.push_back({area, 0});
	}
	while(!pending.empty())
	{
		const auto here = pending.front();
		pending.pop_front();
		for(const int next : all[here.area].neighbours)
		{
			if(seen[next])
				continue;
			seen[next] = true;
			const bool blocked = all[next].blocker != ObjectInstanceID::NONE;
			if(blocked && !passable(all[next].blocker))
				continue;
			const Beyond found{next, here.depth + (blocked ? 1 : 0)};
			result.push_back(found);
			blocked ? pending.push_back(found) : pending.push_front(found);
		}
	}
	return result;
}

namespace
{
/// Walks from the target over everything not known to be impassable until `arrived` gives an area.
template<typename Arrived>
std::optional<Regions::Lead> searchLead(const KnownMap & map, const int3 & target, int maximumSteps, Arrived && arrived)
{
	std::vector<bool> seen(map.tiles.size());
	std::deque<std::pair<int3,int>> pending{{target, 0}};
	seen[map.index(target)] = true;
	while(!pending.empty())
	{
		const auto [tile, steps] = pending.front();
		pending.pop_front();
		if(const std::optional<int> area = arrived(tile))
			return Regions::Lead{*area, tile, steps};
		const auto here = map.tiles[map.index(tile)];
		if(steps == maximumSteps || here == KnownMap::Tile::WATER)
			continue;
		for(const auto & direction : int3::getDirs())
		{
			const int3 next = tile + direction;
			if(!map.contains(next) || seen[map.index(next)] || map.tiles[map.index(next)] == KnownMap::Tile::SOLID)
				continue;
			seen[map.index(next)] = true;
			pending.emplace_back(next, steps + 1);
		}
	}
	return std::nullopt;
}
}

std::optional<Regions::Lead> Regions::leadTo(const KnownMap & map, const int3 & target, int maximumSteps) const
{
	std::vector<bool> attainable(all.size());
	for(size_t area = 0; area < all.size(); ++area)
		attainable[area] = all[area].reached;
	for(const int exit : exits())
		for(const auto & found : beyond(exit))
			attainable[found.area] = true;
	return searchLead(map, target, maximumSteps, [&](const int3 & tile) -> std::optional<int>
	{
		const int area = areaAt(tile);
		return area != unassigned && attainable[area] ? std::optional(area) : std::nullopt;
	});
}

std::optional<Regions::Lead> Regions::leadToWater(const KnownMap & map, const int3 & target, int maximumSteps)
{
	return searchLead(map, target, maximumSteps, [&](const int3 & tile)
		{ return map.tiles[map.index(tile)] == KnownMap::Tile::WATER ? std::optional(unassigned) : std::nullopt; });
}
}
