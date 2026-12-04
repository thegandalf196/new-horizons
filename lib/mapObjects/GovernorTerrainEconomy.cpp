/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorTerrainEconomy.h"
#include "GovernorLandUse.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"

#include <array>

namespace newHorizonsGovernors
{
namespace
{
bool isStaticObjectTile(const CMap & map, const TerrainTile & tile)
{
	const auto staticObject = [&map](ObjectInstanceID id)
	{
		const auto * object = map.getObject(id);
		return object && object->ID != Obj::HERO;
	};
	return std::ranges::any_of(tile.blockingObjects, staticObject)
		|| std::ranges::any_of(tile.visitableObjects, staticObject);
}

bool isClaimedOpenTile(const CGTownInstance & town, const int3 & position)
{
	const auto & map = town.cb->gameState().getMap();
	if(!map.isInTheMap(position) || map.governorJurisdictionTown(position) != town.id)
		return false;
	const auto & tile = map.getTile(position);
	return !tile.hasRoad() && !isStaticObjectTile(map, tile);
}

bool isAccessibleShore(const CGTownInstance & town, const int3 & position)
{
	if(!isClaimedOpenTile(town, position))
		return false;
	const auto & tile = town.cb->gameState().getMap().getTile(position);
	return tile.isLand() && tile.getTerrain()->isPassable();
}

bool isFisheryTile(const CGTownInstance & town, const int3 & position)
{
	const auto & map = town.cb->gameState().getMap();
	if(!isClaimedOpenTile(town, position) || !map.getTile(position).isWater())
		return false;
	for(int dy = -1; dy <= 1; ++dy)
		for(int dx = -1; dx <= 1; ++dx)
			if((dx != 0 || dy != 0) && isAccessibleShore(town, position + int3(dx, dy, 0)))
				return true;
	return false;
}

bool containsPosition(std::span<const int3> positions, const int3 & position)
{
	return std::ranges::find(positions, position) != positions.end();
}

int countPastureTiles(const CGTownInstance & town, std::span<const int3> additionalSalted,
	std::span<const int3> additionallyReclaimed)
{
	int result = 0;
	for(const auto & position : town.cb->gameState().getMap().governorJurisdictionTiles(town.id))
	{
		if(!isFertileGovernorTile(town, position) || containsPosition(additionalSalted, position))
			continue;
		if(!isSaltedGround(town, position) || containsPosition(additionallyReclaimed, position))
			++result;
	}
	return result;
}

int boundedRank(int rank)
{
	return std::clamp(rank, 0, 5);
}
}

bool isFertileGovernorTile(const CGTownInstance & town, const int3 & position)
{
	if(!isClaimedOpenTile(town, position))
		return false;
	const auto & tile = town.cb->gameState().getMap().getTile(position);
	return tile.getTerrainID() == ETerrainId::GRASS && tile.getTerrain()->isPassable();
}

int terrainProjectCapacity(int rank)
{
	constexpr std::array capacities{0, 6, 12, 20, 30, 40};
	return capacities.at(boundedRank(rank));
}

bool terrainProjectType(ProjectType type)
{
	return type == ProjectType::PASTURES || type == ProjectType::FISHERY
		|| type == ProjectType::CISTERNS || type == ProjectType::STONE_QUARRY;
}

int terrainEligibleTiles(const CGTownInstance & town, ProjectType type)
{
	if(type == ProjectType::PASTURES)
		return countPastureTiles(town, {}, {});
	int result = 0;
	const auto & map = town.cb->gameState().getMap();
	for(const auto & position : map.governorJurisdictionTiles(town.id))
	{
		if(type == ProjectType::FISHERY)
		{
			result += isFisheryTile(town, position);
			continue;
		}
		if(!isClaimedOpenTile(town, position))
			continue;
		const auto & tile = map.getTile(position);
		if(type == ProjectType::CISTERNS)
			result += tile.getTerrainID() == ETerrainId::SAND && tile.getTerrain()->isPassable();
		else if(type == ProjectType::STONE_QUARRY)
			result += tile.getTerrainID() == ETerrainId::ROUGH || tile.getTerrainID() == ETerrainId::ROCK;
	}
	return result;
}

int64_t pastureDailyGold(const CGTownInstance & town, int rank,
	std::span<const int3> additionalSalted, std::span<const int3> additionallyReclaimed)
{
	if(rank <= 0)
		return 0;
	return 10LL * std::min(terrainProjectCapacity(rank), countPastureTiles(town, additionalSalted, additionallyReclaimed));
}

int64_t fisheryDailyGold(const CGTownInstance & town, int rank)
{
	if(rank <= 0)
		return 0;
	return 10LL * std::min(terrainProjectCapacity(rank), terrainEligibleTiles(town, ProjectType::FISHERY));
}

int quarryConstructionOreDiscount(const CGTownInstance & town, int rank)
{
	if(rank <= 0)
		return 0;
	return std::min(boundedRank(rank), terrainEligibleTiles(town, ProjectType::STONE_QUARRY));
}

std::optional<ProjectQuote> terrainProjectQuote(const CGTownInstance & town, ProjectType type)
{
	if(!projectTracksEnabled(*town.cb) || !town.getOwner().isValidPlayer() || !terrainProjectType(type))
		return std::nullopt;
	const int rank = currentLevel(town, type);
	const int eligible = terrainEligibleTiles(town, type);
	if(rank >= 5 || eligible == 0)
		return std::nullopt;
	ProjectQuote result;
	result.targetLevel = rank + 1;
	result.eligibleTiles = eligible;
	result.nextCapacity = terrainProjectCapacity(result.targetLevel);
	result.cost[GameResID::GOLD] = 1000 * result.targetLevel;
	result.cost[GameResID::WOOD] = 3 * result.targetLevel;
	result.cost[GameResID::ORE] = 3 * result.targetLevel;
	result.requiredWork = (400 + 200LL * result.targetLevel) * WORK_SCALE;
	if(type == ProjectType::PASTURES || type == ProjectType::FISHERY)
	{
		const int capacity = terrainProjectCapacity(rank);
		const int before = 10 * std::min(eligible, capacity);
		const int after = 10 * std::min(eligible, result.nextCapacity);
		const bool pasture = type == ProjectType::PASTURES;
		result.dailyIncomeIncrease[GameResID::GOLD] = after - before;
		result.effectDescription = std::to_string(eligible)
			+ (pasture ? " eligible Grass tiles. Capacity " : " claimed shoreline water tiles. Capacity ")
			+ std::to_string(capacity) + " -> " + std::to_string(result.nextCapacity) + " tiles.\n"
			+ (pasture ? "Pasture" : "Fishery") + " income before handicap "
			+ std::to_string(before) + " -> " + std::to_string(after) + " Gold per day.";
	}
	else if(type == ProjectType::CISTERNS)
	{
		result.manaRecoveryIncrease = 2;
		result.nextCapacity = 2 * result.targetLevel;
		result.effectDescription = "Cistern recovery " + std::to_string(2 * rank) + " -> "
			+ std::to_string(result.nextCapacity) + " normal mana per completed dawn for friendly heroes on claimed Sand.\n"
			"Recovery stops at each hero's normal mana maximum.";
	}
	else
	{
		const int before = std::min(rank, eligible);
		result.nextCapacity = std::min(result.targetLevel, eligible);
		result.constructionOreDiscountIncrease = result.nextCapacity - before;
		result.effectDescription = std::to_string(eligible) + " eligible Rough or Rock tiles.\n"
			"Construction and fortification discount " + std::to_string(before) + " -> "
			+ std::to_string(result.nextCapacity) + " Ore per order, capped at the order's Ore cost.";
	}
	result.effectDescription += "\nRequires the governor inside this district.";
	return result;
}

TerrainDailyIncome terrainDailyIncome(const CGTownInstance & town)
{
	if(!projectTracksEnabled(*town.cb) || !canWorkOnProject(town))
		return {};
	return {pastureDailyGold(town, currentLevel(town, ProjectType::PASTURES)),
		fisheryDailyGold(town, currentLevel(town, ProjectType::FISHERY))};
}

int64_t terrainDailyGold(const CGTownInstance & town)
{
	const auto income = terrainDailyIncome(town);
	return income.pastures + income.fishery;
}

ResourceSet applyQuarryConstructionDiscount(const CGTownInstance & town, ResourceSet cost)
{
	if(projectTracksEnabled(*town.cb) && canWorkOnProject(town))
		cost[GameResID::ORE] -= std::min<TResource>(cost[GameResID::ORE],
			quarryConstructionOreDiscount(town, currentLevel(town, ProjectType::STONE_QUARRY)));
	return cost;
}

int cisternManaRecovery(const CGHeroInstance & hero)
{
	if(!hero.cb || !projectTracksEnabled(*hero.cb) || !hero.getOwner().isValidPlayer())
		return 0;
	const auto & map = hero.cb->gameState().getMap();
	const auto position = hero.visitablePos();
	if(!map.isInTheMap(position) || map.getTile(position).getTerrainID() != ETerrainId::SAND)
		return 0;
	const auto * town = dynamic_cast<const CGTownInstance *>(map.getObject(map.governorJurisdictionTown(position)));
	if(!town || !town->getOwner().isValidPlayer()
		|| hero.cb->getPlayerRelations(hero.getOwner(), town->getOwner()) == PlayerRelations::ENEMIES
		|| !canWorkOnProject(*town))
		return 0;
	return 2 * boundedRank(currentLevel(*town, ProjectType::CISTERNS));
}
}
