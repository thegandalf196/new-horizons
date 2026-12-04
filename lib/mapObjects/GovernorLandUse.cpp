/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorLandUse.h"
#include "GovernorTerrainEconomy.h"
#include "CGTownInstance.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"

#include <algorithm>
#include <array>
#include <tuple>

ObjectInstanceID CMap::governorSaltedGround(const int3 & tile) const
{
	const auto found = governorAdministration.saltedGround.find(tile);
	return found == governorAdministration.saltedGround.end() ? ObjectInstanceID::NONE : found->second;
}

int CMap::governorSaltedTileCount(ObjectInstanceID town) const
{
	return static_cast<int>(std::ranges::count_if(governorAdministration.saltedGround,
		[town](const auto & entry) { return entry.second == town; }));
}

void CMap::applyGovernorLandUse(ObjectInstanceID town, const std::vector<int3> & tiles, bool salted)
{
	if(!town.hasValue() || tiles.empty())
		throw std::runtime_error("Land project requires a governing town and target tiles");
	auto updated = governorAdministration.saltedGround;
	for(const auto & tile : tiles)
	{
		if(governorJurisdictionTown(tile) != town)
			throw std::runtime_error("Land project target lies outside its town's claim");
		const auto existing = updated.find(tile);
		if(salted && existing == updated.end())
			updated.emplace(tile, town);
		else if(!salted && existing != updated.end() && existing->second == town)
			updated.erase(existing);
		else
			throw std::runtime_error("Land project targets stale land use");
	}
	governorAdministration.saltedGround = std::move(updated);
}

namespace newHorizonsGovernors
{
namespace
{
const CMap & landMap(const CGTownInstance & town)
{
	return town.cb->gameState().getMap();
}

bool isOrder(ProjectType type)
{
	return type == ProjectType::SALT_THE_EARTH || type == ProjectType::LAND_RECLAMATION;
}

bool isSalting(ProjectType type)
{
	return type == ProjectType::SALT_THE_EARTH || type == ProjectType::SALTING_PROGRAM;
}

bool canSalt(const CGTownInstance & town)
{
	return town.getFactionID() == FactionID::NECROPOLIS && town.hasBuilt(BuildingID::DWELL_LVL_1);
}

bool eligibleLandTile(const CGTownInstance & town, ProjectType type, const int3 & tile, bool requireVisible)
{
	return (!requireVisible || town.cb->isVisibleFor(tile, town.getOwner())) && isFertileGovernorTile(town, tile)
		&& isSaltedGround(town, tile) != isSalting(type);
}

int growthAt(const CGTownInstance & town, int rank, int salted)
{
	return canSalt(town) ? std::min(salted, saltGrowthCapacity(rank)) : 0;
}

CreatureID skeletonType(const CGTownInstance & town)
{
	if(town.hasBuilt(BuildingID::DWELL_LVL_1_UP))
		return CreatureID(CreatureID::decode("core:skeletonWarrior"));
	return CreatureID(CreatureID::decode("core:skeleton"));
}

std::optional<ProjectQuote> landProgramQuote(const CGTownInstance & town, ProjectType type)
{
	const auto order = isSalting(type) ? ProjectType::SALT_THE_EARTH : ProjectType::LAND_RECLAMATION;
	const auto rank = currentLevel(town, type);
	const auto salted = landMap(town).governorSaltedTileCount(town.id);
	if(rank >= 5 || (!rank && salted == 0 && eligibleGovernorLandTiles(town, order).empty()))
		return std::nullopt;
	constexpr std::array gold{1200, 2400, 4000, 6800, 10000};
	constexpr std::array work{500, 800, 1100, 1500, 2000};
	ProjectQuote quote;
	quote.targetLevel = rank + 1;
	quote.cost[EGameResID::GOLD] = gold.at(rank);
	quote.requiredWork = work.at(rank) * WORK_SCALE;
	quote.nextCapacity = quote.targetLevel;
	quote.effectDescription = "Treat up to " + std::to_string(quote.targetLevel) + " tile(s) in each subsequent order.";
	if(isSalting(type))
	{
		quote.effectDescription += " Salted land can add up to " + std::to_string(saltGrowthCapacity(quote.targetLevel))
			+ " Skeletons per week to the town's recruitment stock.";
		const auto growth = growthAt(town, quote.targetLevel, salted) - growthAt(town, rank, salted);
		if(growth != 0)
			quote.weeklyGrowthIncrease.emplace_back(skeletonType(town), growth);
	}
	return quote;
}

bool validLandOrder(const CGTownInstance & town, ProjectType type, const std::vector<int3> & tiles,
	int programRank, bool requireVisible)
{
	return programRank >= 1 && programRank <= 5 && !tiles.empty() && tiles.size() <= static_cast<size_t>(programRank)
		&& std::ranges::is_sorted(tiles) && std::ranges::adjacent_find(tiles) == tiles.end()
		&& std::ranges::all_of(tiles, [&](const int3 & tile) { return eligibleLandTile(town, type, tile, requireVisible); });
}

ProjectQuote landOrderQuote(const CGTownInstance & town, ProjectType type, const std::vector<int3> & tiles, int programRank)
{
	ProjectQuote quote;
	quote.targetLevel = programRank;
	const auto size = static_cast<int>(tiles.size());
	quote.eligibleTiles = size;
	quote.nextCapacity = quote.targetLevel;
	quote.cost[EGameResID::GOLD] = (isSalting(type) ? 120 : 180) * size;
	if(isSalting(type))
		quote.cost[EGameResID::SULFUR] = (size + 1) / 2;
	quote.requiredWork = (200 + 100 * size) * WORK_SCALE;

	const int pastureRank = currentLevel(town, ProjectType::PASTURES);
	const auto before = pastureDailyGold(town, pastureRank);
	const auto after = isSalting(type) ? pastureDailyGold(town, pastureRank, tiles)
		: pastureDailyGold(town, pastureRank, {}, tiles);
	quote.dailyIncomeIncrease[EGameResID::GOLD] = after - before;
	const auto salted = landMap(town).governorSaltedTileCount(town.id);
	const auto saltRank = isSalting(type) ? programRank : currentLevel(town, ProjectType::SALTING_PROGRAM);
	const int growthBefore = growthAt(town, saltRank, salted);
	const int growthAfter = growthAt(town, saltRank, salted + (isSalting(type) ? size : -size));
	const int growth = growthAfter - growthBefore;
	if(growth != 0)
		quote.weeklyGrowthIncrease.emplace_back(skeletonType(town), growth);
	quote.effectDescription = "Pasture income: " + std::to_string(before) + " to " + std::to_string(after) + " Gold per day."
		+ " Skeleton recruitment growth: " + std::to_string(growthBefore) + " to " + std::to_string(growthAfter) + " per week.";
	return quote;
}
}

bool isSaltedGround(const CGTownInstance & town, const int3 & tile)
{
	return landMap(town).governorSaltedGround(tile) == town.id;
}

bool landProjectType(ProjectType type)
{
	return isOrder(type) || type == ProjectType::SALTING_PROGRAM || type == ProjectType::RECLAMATION_PROGRAM;
}

int saltGrowthCapacity(int rank)
{
	return 4 * std::clamp(rank, 0, 5);
}

int maximumLandOrderTiles(const CGTownInstance & town, ProjectType type)
{
	if(!isOrder(type) || !projectTracksEnabled(*town.cb) || (isSalting(type) && !canSalt(town)))
		return 0;
	return currentLevel(town, isSalting(type) ? ProjectType::SALTING_PROGRAM : ProjectType::RECLAMATION_PROGRAM);
}

std::vector<int3> eligibleGovernorLandTiles(const CGTownInstance & town, ProjectType type)
{
	if(!isOrder(type) || !town.getOwner().isValidPlayer() || !projectTracksEnabled(*town.cb)
		|| (isSalting(type) && !canSalt(town)))
		return {};
	auto tiles = landMap(town).governorJurisdictionTiles(town.id);
	std::erase_if(tiles, [&](const int3 & tile) { return !eligibleLandTile(town, type, tile, true); });
	const auto entrance = town.visitablePos();
	std::ranges::sort(tiles, {}, [&](const int3 & tile) { return std::make_tuple(entrance.dist2dSQ(tile), tile); });
	return tiles;
}

std::vector<int3> automaticGovernorLandTiles(const CGTownInstance & town, ProjectType type)
{
	const int maximum = maximumLandOrderTiles(town, type);
	if(maximum <= 0)
		return {};
	auto tiles = eligibleGovernorLandTiles(town, type);
	if(tiles.size() > static_cast<size_t>(maximum))
		tiles.resize(maximum);
	std::ranges::sort(tiles);
	return tiles;
}

std::optional<ProjectQuote> landProjectQuote(const CGTownInstance & town, ProjectType type, const std::vector<int3> & tiles)
{
	if(!landProjectType(type) || !town.getOwner().isValidPlayer() || !projectTracksEnabled(*town.cb)
		|| (isSalting(type) && !canSalt(town)))
		return std::nullopt;
	if(isOrder(type))
	{
		const auto selected = tiles.empty() ? automaticGovernorLandTiles(town, type) : tiles;
		return futureLandOrderQuote(town, type, selected, maximumLandOrderTiles(town, type));
	}
	return tiles.empty() ? landProgramQuote(town, type) : std::nullopt;
}

std::optional<ProjectQuote> futureLandOrderQuote(const CGTownInstance & town, ProjectType type,
	const std::vector<int3> & tiles, int programRank)
{
	if(!isOrder(type) || !town.getOwner().isValidPlayer() || !projectTracksEnabled(*town.cb)
		|| (isSalting(type) && !canSalt(town)) || !validLandOrder(town, type, tiles, programRank, true))
		return std::nullopt;
	return landOrderQuote(town, type, tiles, programRank);
}

bool canAdvanceLandProject(const CGTownInstance & town, const ProjectState & project)
{
	if(!projectTracksEnabled(*town.cb) || (isSalting(project.type) && !canSalt(town)))
		return false;
	if(!isOrder(project.type))
		return project.targetLevel == currentLevel(town, project.type) + 1 && project.targetLevel <= 5;
	return project.targetLevel == maximumLandOrderTiles(town, project.type)
		&& validLandOrder(town, project.type, project.targetTiles, project.targetLevel, false);
}

void applyLandProject(CMap & map, const CGTownInstance & town, const ProjectState & project)
{
	if(!canAdvanceLandProject(town, project))
		throw std::runtime_error("Ineligible Governor land project completion");
	if(isOrder(project.type))
		map.applyGovernorLandUse(town.id, project.targetTiles, isSalting(project.type));
	else
		map.storeGovernorProjectRank(project.type, town.id, project.targetLevel);
}

int saltedGroundGrowth(const CGTownInstance & town, CreatureID creature)
{
	if(!canSalt(town) || creature != skeletonType(town) || !projectTracksEnabled(*town.cb))
		return 0;
	const int rank = currentLevel(town, ProjectType::SALTING_PROGRAM);
	if(rank == 0 || !canWorkOnProject(town))
		return 0;
	return growthAt(town, rank, landMap(town).governorSaltedTileCount(town.id));
}
}
