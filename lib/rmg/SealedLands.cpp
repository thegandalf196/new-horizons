/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SealedLands.h"

#include "CMapGenOptions.h"
#include "RmgMap.h"

#include "../entities/ResourceTypeHandler.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapping/CMap.h"
#include "../pathfinder/NewHorizonsProtectedMobility.h"

#include <set>
#include <stdexcept>

namespace rmg
{
namespace
{
/// Each pair of neighbouring tiles is met once.
constexpr std::array<std::pair<int, int>, 4> FORWARD_STEPS{{{1, 0}, {-1, 1}, {0, 1}, {1, 1}}};

template<typename Visitor>
void forEachTile(const int3 & size, Visitor && visit)
{
	for(int z = 0; z < size.z; ++z)
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
				visit(int3(x, y, z));
}

int3 sizeOf(const CMap & map)
{
	return int3(map.width, map.height, map.levels());
}

size_t indexIn(const int3 & size, const int3 & tile)
{
	return (static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x;
}

bool isOpen(const CMap & map, const int3 & tile)
{
	const auto & ground = map.getTile(tile);
	return ground.entrableTerrain() && (!ground.blocked() || ground.visitable());
}

/// Objects with the same key lead to each other. The two kinds of one-way monoliths share theirs.
std::pair<int, int> channelOf(const CGTeleport & teleport)
{
	const int kind = teleport.ID == Obj::MONOLITH_ONE_WAY_EXIT ? Obj::MONOLITH_ONE_WAY_ENTRANCE : teleport.ID.getNum();
	return {kind, teleport.subID.getNum()};
}

class Teleporters
{
	std::map<std::pair<int, int>, std::vector<int3>> exits;
	std::map<int3, std::pair<int, int>> entrances;

public:
	explicit Teleporters(const CMap & map)
	{
		for(const auto * teleport : map.getObjects<CGTeleport>())
		{
			exits[channelOf(*teleport)].push_back(teleport->visitablePos());
			entrances[teleport->visitablePos()] = channelOf(*teleport);
		}
	}

	template<typename Reach>
	void follow(const int3 & tile, Reach && reach) const
	{
		if(const auto entrance = entrances.find(tile); entrance != entrances.end())
			for(const auto & exit : exits.at(entrance->second))
				reach(exit);
	}
};

/// Tiles that can be reached from the given ones by teleporters and by steps the caller allows.
template<typename MayStep>
std::vector<bool> flood(const CMap & map, std::vector<int3> pending, MayStep && mayStep)
{
	const Teleporters teleporters(map);
	const auto size = sizeOf(map);
	std::vector<bool> reached(static_cast<size_t>(size.x) * size.y * size.z);
	for(const auto & start : pending)
		reached[indexIn(size, start)] = true;
	const auto reach = [&](const int3 & tile)
	{
		if(reached[indexIn(size, tile)])
			return;
		reached[indexIn(size, tile)] = true;
		pending.push_back(tile);
	};
	while(!pending.empty())
	{
		const int3 tile = pending.back();
		pending.pop_back();
		for(const auto & direction : int3::getDirs())
			if(const int3 next = tile + direction; map.isInTheMap(next) && mayStep(tile, next))
				reach(next);
		teleporters.follow(tile, reach);
	}
	return reached;
}
}

std::map<TRmgTemplateZoneId, LandId> SealedLands::landsOf(const CRmgTemplate & source)
{
	std::map<TRmgTemplateZoneId, LandId> result;
	for(const auto & [first, zone] : source.getZones())
	{
		if(result.contains(first))
			continue;
		const LandId land = result.empty() ? 0 : std::ranges::max_element(result, {}, [](const auto & entry) { return entry.second; })->second + 1;
		std::vector<TRmgTemplateZoneId> pending{first};
		result[first] = land;
		while(!pending.empty())
		{
			const auto current = pending.back();
			pending.pop_back();
			for(const auto & link : source.getConnectedZoneIds())
			{
				if(!link.needsPassage() || (link.getZoneA() != current && link.getZoneB() != current))
					continue;
				const auto other = link.getOtherZoneId(current);
				if(result.try_emplace(other, land).second)
					pending.push_back(other);
			}
		}
	}
	return result;
}

std::map<LandId, LandContents> SealedLands::contentsOf(const CRmgTemplate & source, const MapRichness & richness, int seed)
{
	std::map<LandId, LandContents> result;
	const auto lands = landsOf(source);
	for(const auto & [id, zone] : richness.zonesOf(source, seed))
	{
		auto & contents = result[lands.at(id)];
		for(const auto & towns : {zone.getPlayerTowns(), zone.getNeutralTowns()})
			contents.towns += towns.getTownCount() + towns.getCastleCount();
		for(const auto & [resource, count] : zone.getMinesInfo())
			if(count)
				contents.mines[resource] += count;
	}
	return result;
}

void SealedLands::validateTemplate(const CRmgTemplate & source)
{
	std::map<LandId, int> players;
	const auto lands = landsOf(source);
	for(const auto & [id, zone] : source.getZones())
		players[lands.at(id)] += zone->getType() == ETemplateZoneType::PLAYER_START ? 1 : 0;
	if(players.size() != 2 || std::ranges::any_of(players, [](const auto & land) { return land.second != 1; }))
		throw std::runtime_error("Sealed lands need two groups of zones without a link between them, each with one player");
	if(source.getMapSizes().second.z != 1)
		throw std::runtime_error("Sealed lands need maps of one level");
	if(source.getWaterContentAllowed() != std::set{EWaterContent::NONE})
		throw std::runtime_error("Sealed lands need maps without water");
}

SealedLands::SealedLands(const RmgMap & map, const CRmgTemplate & source, int seed)
	: size(map.width(), map.height(), map.levels())
	, promised(contentsOf(source, map.getMapGenOptions().getRichness(), seed))
{
	const auto lands = landsOf(source);
	tiles.reserve(static_cast<size_t>(size.x) * size.y * size.z);
	forEachTile(size, [&](const int3 & tile)
	{
		// A zone of water is not in the template. It is a land of its own, and the check refuses the map.
		const auto found = lands.find(map.getZoneID(tile));
		tiles.push_back(found == lands.end() ? -1 : found->second);
	});
}

SealedLands::SealedLands(const int3 & size, std::vector<LandId> landOfTile, std::map<LandId, LandContents> promised)
	: size(size)
	, tiles(std::move(landOfTile))
	, promised(std::move(promised))
{
	if(tiles.size() != static_cast<size_t>(size.x) * size.y * size.z)
		throw std::runtime_error("Sealed lands need the land of every tile");
}

size_t SealedLands::index(const int3 & tile) const
{
	return indexIn(size, tile);
}

std::vector<int3> SealedLands::borderTiles() const
{
	std::set<int3> border;
	forEachTile(size, [&](const int3 & tile)
	{
		for(const auto & [x, y] : FORWARD_STEPS)
		{
			const int3 next = tile + int3(x, y, 0);
			if(next.x < 0 || next.x >= size.x || next.y >= size.y || landAt(tile) == landAt(next))
				continue;
			border.insert(tile);
			border.insert(next);
		}
	});
	return {border.begin(), border.end()};
}

std::optional<LandFault> SealedLands::crossingFault(const CMap & map) const
{
	std::optional<LandFault> fault;
	const auto & barriers = map.getProtectedAdventureMobilityTiles();
	forEachTile(size, [&](const int3 & tile)
	{
		if(fault)
			return;
		if(map.getTile(tile).isWater())
		{
			fault = LandFault{LandFault::Kind::WATER, "water at " + tile.toString()};
			return;
		}
		// Every longer flight and every Dimension Door is a row of such steps.
		for(const auto & [x, y] : FORWARD_STEPS)
		{
			const int3 next = tile + int3(x, y, 0);
			if(map.isInTheMap(next) && landAt(tile) != landAt(next) && newHorizonsProtectedMobility::segmentClear(barriers, tile, next))
				fault = LandFault{LandFault::Kind::BORDER_GAP, "between " + tile.toString() + " and " + next.toString()};
		}
	});
	if(fault)
		return fault;

	std::map<std::pair<int, int>, LandId> channels;
	for(const auto * teleport : map.getObjects<CGTeleport>())
	{
		// Gates find their pair by distance when the game starts.
		const auto channel = channels.try_emplace(channelOf(*teleport), landAt(teleport->visitablePos())).first;
		if(teleport->ID == Obj::SUBTERRANEAN_GATE || channel->second != landAt(teleport->visitablePos()))
			return LandFault{LandFault::Kind::TELEPORT, "teleporter at " + teleport->visitablePos().toString()};
	}
	return std::nullopt;
}

std::optional<LandFault> SealedLands::walkingFault(const CMap & map) const
{
	std::map<LandId, std::vector<int3>> starts;
	for(const auto * town : map.getObjects<CGTownInstance>())
		if(town->getOwner().isValidPlayer())
			starts[landAt(town->visitablePos())].push_back(town->visitablePos());

	for(const auto & promise : promised)
	{
		const LandId land = promise.first;
		if(!starts.contains(land))
			return LandFault{LandFault::Kind::NO_START, "land " + std::to_string(land)};
		const auto reached = flood(map, starts.at(land), [&](const int3 &, const int3 & next) { return isOpen(map, next); });
		std::optional<LandFault> fault;
		forEachTile(size, [&](const int3 & tile)
		{
			if(!fault && reached[index(tile)] && landAt(tile) != land)
				fault = LandFault{LandFault::Kind::WALK, "to " + tile.toString()};
		});
		if(fault)
			return fault;
		for(const auto * object : map.getObjects())
			if((object->ID == Obj::TOWN || object->ID == Obj::MINE) && landAt(object->visitablePos()) == land && !reached[index(object->visitablePos())])
				return LandFault{LandFault::Kind::CUT_OFF, object->getObjectNameTextID() + " at " + object->visitablePos().toString()};
	}
	return std::nullopt;
}

std::optional<LandFault> SealedLands::contentsFault(const CMap & map) const
{
	std::map<LandId, LandContents> found;
	for(const auto * town : map.getObjects<CGTownInstance>())
		++found[landAt(town->visitablePos())].towns;
	for(const auto * mine : map.getObjects<CGMine>())
		++found[landAt(mine->visitablePos())].mines[mine->producedResource];

	for(const auto & [land, contents] : promised)
	{
		if(found[land].towns < contents.towns)
			return LandFault{LandFault::Kind::MISSING, "town in land " + std::to_string(land)};
		for(const auto & [resource, count] : contents.mines)
			if(found[land].mines[resource] < count)
				return LandFault{LandFault::Kind::MISSING, resource.toResource()->getJsonKey() + " mine in land " + std::to_string(land)};
	}
	return std::nullopt;
}

std::optional<LandFault> SealedLands::findFault(const CMap & map) const
{
	if(sizeOf(map) != size)
		throw std::runtime_error("Sealed lands belong to a map of another size");
	if(auto fault = crossingFault(map))
		return fault;
	if(auto fault = walkingFault(map))
		return fault;
	return contentsFault(map);
}

bool sealedApart(const CMap & map, const int3 & from, const int3 & to)
{
	const auto & barriers = map.getProtectedAdventureMobilityTiles();
	if(barriers.empty() || !map.isInTheMap(from) || !map.isInTheMap(to))
		return false;
	const auto reached = flood(map, {from}, [&](const int3 & tile, const int3 & next)
	{
		return newHorizonsProtectedMobility::segmentClear(barriers, tile, next) || (isOpen(map, tile) && isOpen(map, next));
	});
	return !reached[indexIn(sizeOf(map), to)];
}
}
