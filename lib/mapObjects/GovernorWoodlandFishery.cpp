/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectExpansion.h"
#include "GovernorProjectBalance.h"
#include "GovernorTerrainEconomy.h"
#include "CGTownInstance.h"
#include "../CCreatureHandler.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"

namespace newHorizonsGovernors
{
namespace
{
/// Woodland is a claimed tile covered by a placed tree obstacle. Adventure terrain
/// has no forest type: H3 and the random map generator draw woods as these objects.
bool isTreeObstacle(const CGObjectInstance * object)
{
	if(!object)
		return false;
	switch(object->ID.toEnum())
	{
		case Obj::OAK_TREES:
		case Obj::PINE_TREES:
		case Obj::TREES:
		case Obj::WILLOW_TREES:
			return true;
		default:
			return false;
	}
}

int forestryStep(const CGTownInstance & town, int rank)
{
	const int perStep = detail::balance(*town.cb, "forestryTilesPerStep", 4);
	return std::min(std::clamp(rank, 0, 5), woodlandTiles(town) / perStep);
}

int fisheryTiles(const CGTownInstance & town)
{
	return terrainEligibleTiles(town, ProjectType::FISHERY);
}

int fisheryStep(const CGTownInstance & town, int rank, int tiles)
{
	return std::min(std::clamp(rank, 0, 5), tiles / detail::balance(*town.cb, "fisheryTilesPerStep", 6));
}

bool coreCreature(const CGTownInstance & town, CreatureID creature)
{
	if(const auto category = town.cb->getCreatureCategory(creature))
		return category->category == newHorizonsCreatures::CreatureCategory::CORE;
	// Without a captured category row, the first three tiers form the core lines.
	const auto * entity = creature.toCreature();
	return entity && entity->getLevel() >= 1 && entity->getLevel() <= 3;
}

std::vector<CreatureID> builtCoreLines(const CGTownInstance & town)
{
	std::vector<CreatureID> result;
	for(const auto & [available, line] : town.creatures)
		if(!line.empty() && coreCreature(town, line.back()))
			result.push_back(line.back());
	return result;
}
}

int woodlandTiles(const CGTownInstance & town)
{
	const auto & map = town.cb->gameState().getMap();
	int result = 0;
	for(const auto & position : map.governorJurisdictionTiles(town.id))
	{
		if(!map.isInTheMap(position) || map.governorJurisdictionTown(position) != town.id)
			continue;
		const auto & tile = map.getTile(position);
		result += std::ranges::any_of(tile.blockingObjects, [&map](ObjectInstanceID id) { return isTreeObstacle(map.getObject(id)); });
	}
	return result;
}

int forestryWoodDiscount(const CGTownInstance & town, int completedRank)
{
	if(completedRank <= 0)
		return 0;
	return forestryStep(town, completedRank) * detail::balance(*town.cb, "forestryWoodPerStep", 1);
}

ResourceSet applyForestryConstructionDiscount(const CGTownInstance & town, ResourceSet cost)
{
	if(const int rank = activeExpansionRank(town, ProjectType::FORESTRY))
		cost[GameResID::WOOD] -= std::min<TResource>(cost[GameResID::WOOD], forestryWoodDiscount(town, rank));
	return cost;
}

int fisheryGrowthStep(const CGTownInstance & town, int completedRank)
{
	return completedRank > 0 ? fisheryStep(town, completedRank, fisheryTiles(town)) : 0;
}

int fisheryCreatureGrowth(const CGTownInstance & town, CreatureID creature)
{
	if(!town.cb || !projectExpansionEnabled(*town.cb) || !canWorkOnProject(town) || !coreCreature(town, creature))
		return 0;
	return fisheryGrowthStep(town, currentLevel(town, ProjectType::FISHERY))
		* detail::balance(*town.cb, "fisheryGrowthPerStep", 1);
}

std::optional<ProjectQuote> fisheryGrowthQuote(const CGTownInstance & town)
{
	const int rank = currentLevel(town, ProjectType::FISHERY);
	const int tiles = fisheryTiles(town);
	const auto row = [&town](size_t index, int fallback) { return detail::balanceAt(*town.cb, "fisheryQuote", index, fallback); };
	if(rank >= std::clamp(row(5, 5), 1, 5) || fisheryStep(town, 1, tiles) == 0)
		return std::nullopt;
	ProjectQuote quote;
	quote.targetLevel = rank + 1;
	quote.eligibleTiles = tiles;
	quote.cost[GameResID::GOLD] = row(0, 1000) * quote.targetLevel;
	quote.cost[GameResID::WOOD] = row(1, 3) * quote.targetLevel;
	quote.cost[GameResID::ORE] = row(2, 3) * quote.targetLevel;
	quote.requiredWork = (row(3, 400) + static_cast<int64_t>(row(4, 200)) * quote.targetLevel) * WORK_SCALE;
	const int perStep = detail::balance(*town.cb, "fisheryGrowthPerStep", 1);
	const int before = fisheryStep(town, rank, tiles) * perStep;
	const int after = fisheryStep(town, quote.targetLevel, tiles) * perStep;
	quote.nextCapacity = after;
	for(const auto creature : builtCoreLines(town))
		if(after > before)
			quote.weeklyGrowthIncrease.emplace_back(creature, after - before);
	quote.effectDescription = std::to_string(tiles) + " claimed shoreline water tiles. Weekly growth of each core creature line +"
		+ std::to_string(before) + " -> +" + std::to_string(after) + ", one step per "
		+ std::to_string(detail::balance(*town.cb, "fisheryTilesPerStep", 6)) + " tiles up to the completed rank."
		"\nRecruits cost the normal price. The Fishery earns no Gold in this match."
		"\nRequires the governor inside this district.";
	return quote;
}
}

namespace newHorizonsGovernors::detail
{
std::optional<ProjectQuote> forestryProjectQuote(const CGTownInstance & town)
{
	if(forestryStep(town, 1) == 0)
		return std::nullopt;
	auto quote = expansionRankQuote(town, ProjectType::FORESTRY);
	if(!quote)
		return std::nullopt;
	const int before = forestryWoodDiscount(town, quote->targetLevel - 1);
	const int after = forestryWoodDiscount(town, quote->targetLevel);
	quote->eligibleTiles = woodlandTiles(town);
	quote->nextCapacity = after;
	quote->constructionWoodDiscountIncrease = after - before;
	quote->effectDescription = std::to_string(quote->eligibleTiles) + " claimed woodland tiles (tiles under trees).\n"
		"Construction and fortification discount " + std::to_string(before) + " -> " + std::to_string(after)
		+ " Wood per order, capped at the order's Wood cost.\nRequires the governor inside this district.";
	return quote;
}
}
