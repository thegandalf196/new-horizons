/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectQuotes.h"
#include "GovernorFoundry.h"
#include "GovernorProjectBalance.h"
#include "GovernorProjectExpansion.h"
#include "GovernorProjectRanks.h"
#include "GovernorResearch.h"
#include "GovernorTerrainEconomy.h"
#include "CGTownInstance.h"
#include "CGDwelling.h"
#include "MiscObjects.h"
#include "../CCreatureHandler.h"
#include "../callback/Calendar.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"
#include <limits>

namespace newHorizonsGovernors
{
std::optional<ProjectQuote> foundryProjectQuote(const CGTownInstance & town)
{
	if(!terrainProvisioningEnabled(*town.cb) || !town.getOwner().isValidPlayer())
		return std::nullopt;
	const int rank = currentLevel(town, ProjectType::FOUNDRY);
	const int siteCapacity = effectiveTerrainProjectStep(town, ProjectType::FOUNDRY, 5);
	if(rank >= 5 || siteCapacity == 0)
		return std::nullopt;

	ProjectQuote quote;
	quote.targetLevel = rank + 1;
	quote.eligibleTiles = terrainEligibleTiles(town, ProjectType::FOUNDRY);
	quote.nextCapacity = std::min(siteCapacity, quote.targetLevel);
	const int before = std::min(siteCapacity, rank);
	quote.cartStoresPerWeekIncrease = quote.nextCapacity - before;
	quote.cost[GameResID::GOLD] = 1000 * quote.targetLevel;
	quote.cost[GameResID::WOOD] = 3 * quote.targetLevel;
	quote.cost[GameResID::ORE] = 3 * quote.targetLevel;
	quote.requiredWork = (400 + 200LL * quote.targetLevel) * WORK_SCALE;
	quote.effectDescription = std::to_string(quote.eligibleTiles) + " eligible Lava tiles. "
		+ "Weekly Ammo Cart Stores for resident heroes " + std::to_string(before) + " -> " + std::to_string(quote.nextCapacity) + ".";
	return quote;
}

int foundryWeek(const Calendar & calendar)
{
	return std::max(0, calendar.getCurrentDay() - 1) / calendar.getDaysInWeek();
}

int foundryStoresRemaining(const CGTownInstance & town)
{
	if(!terrainProvisioningEnabled(*town.cb))
		return 0;
	const auto week = foundryWeek(town.cb->getCalendar());
	const auto & map = town.cb->gameState().getMap();
	const int capacity = effectiveTerrainProjectStep(town, ProjectType::FOUNDRY, currentLevel(town, ProjectType::FOUNDRY));
	return std::max(0, capacity - map.governorFoundryStoresUsed(town.id, week));
}
}

namespace newHorizonsGovernors::detail
{
bool affordableRepresentation(ResourceSet & cost, GameResID resource, int64_t amount)
{
	if(amount < 0 || amount > std::numeric_limits<TResource>::max())
		return false;
	cost[resource] = static_cast<TResource>(amount);
	return true;
}

std::optional<newHorizonsCreatures::CreatureCategory> supportedDwellingCategory(const CGDwelling & dwelling, size_t row)
{
	if((dwelling.ID != Obj::CREATURE_GENERATOR1 && dwelling.ID != Obj::CREATURE_GENERATOR4)
		|| dwelling.creatures.size() != 1 || row != 0 || dwelling.creatures.at(row).second.empty())
		return std::nullopt;
	const auto category = dwelling.cb->getCreatureCategory(dwelling.creatures.at(row).second.front());
	if(!category || category->category == newHorizonsCreatures::CreatureCategory::CHAMPION)
		return std::nullopt;
	return category->category;
}

std::optional<ProjectQuote> mineProjectQuote(const CGTownInstance & town, const CGMine & mine, int level)
{
	if(mine.isAbandoned() || mine.producedResource.getNum() < 0 || mine.producedResource.getNum() > 6)
		return std::nullopt;
	const size_t index = level - 1;
	static constexpr int work[] = {700, 1100, 1600, 2200};
	static constexpr int materials[] = {5, 10, 20, 30};
	const size_t resource = mine.producedResource.getNum();
	const int multiplier = detail::balanceAt(*town.cb, "mineCostMultiplierPercent", resource,
		mine.producedResource == GameResID::WOOD || mine.producedResource == GameResID::ORE ? 100 : 200);
	ProjectQuote quote;
	quote.targetLevel = level;
	quote.requiredWork = WORK_SCALE * detail::balanceAt(*town.cb, "mineWork", index, work[index]);
	if(!affordableRepresentation(quote.cost, GameResID::GOLD,
		static_cast<int64_t>(detail::balanceAt(*town.cb, "mineGold", index, 2500 << index)) * multiplier / 100))
		return std::nullopt;
	quote.cost[GameResID::WOOD] = detail::balanceAt(*town.cb, "mineWood", index, materials[index]);
	quote.cost[GameResID::ORE] = detail::balanceAt(*town.cb, "mineOre", index, materials[index]);
	quote.dailyIncomeIncrease[mine.producedResource] = detail::balanceAt(*town.cb, "mineOutputPerGrade", resource,
		mine.producedResource == GameResID::GOLD ? 250 : 1);
	return quote;
}

std::optional<ProjectQuote> dwellingProjectQuote(const CGTownInstance & town, const CGDwelling & dwelling, int level)
{
	const auto category = supportedDwellingCategory(dwelling, 0);
	if(!category)
		return std::nullopt;
	const auto * creature = dwelling.creatures.front().second.front().toCreature();
	if(!creature)
		return std::nullopt;
	for(const auto resource : {GameResID::MERCURY, GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS})
		if(creature->getRecruitCost(resource) != 0)
			return std::nullopt;
	const bool core = *category == newHorizonsCreatures::CreatureCategory::CORE;
	const size_t index = level - 1;
	static constexpr int coreWork[] = {700, 1100, 1600, 2200};
	static constexpr int eliteWork[] = {900, 1400, 2000, 2800};
	static constexpr int materials[] = {5, 10, 20, 30};
	ProjectQuote quote;
	quote.targetLevel = level;
	quote.requiredWork = WORK_SCALE * detail::balanceAt(*town.cb, core ? "dwellingCoreWork" : "dwellingEliteWork",
		index, core ? coreWork[index] : eliteWork[index]);
	const int64_t gold = detail::balanceAt(*town.cb, "dwellingBaseGold", index, 2000 << index)
		+ static_cast<int64_t>(detail::balanceAt(*town.cb, "dwellingCreatureGoldMultiplier", index, 4 * level))
			* creature->getRecruitCost(GameResID::GOLD);
	if(!affordableRepresentation(quote.cost, GameResID::GOLD, gold))
		return std::nullopt;
	quote.cost[GameResID::WOOD] = detail::balanceAt(*town.cb, "dwellingWood", index, materials[index]);
	quote.cost[GameResID::ORE] = detail::balanceAt(*town.cb, "dwellingOre", index, materials[index]);
	quote.weeklyGrowthIncrease.emplace_back(creature->getId(),
		detail::balance(*town.cb, core ? "dwellingCoreGrowthPerGrade" : "dwellingEliteGrowthPerGrade", core ? 2 : 1));
	return quote;
}

std::optional<ProjectQuote> townProjectQuote(const CGTownInstance & town, ProjectType type, SpellID spell)
{
	ProjectQuote quote;
	if(type == ProjectType::JURISDICTION)
	{
		const auto & map = town.cb->gameState().getMap();
		if(!map.canExpandGovernorJurisdiction(town.id))
			return std::nullopt;
		quote.targetLevel = map.governorJurisdictionExpansion(town.id) + 1;
		const size_t index = quote.targetLevel - 1;
		static constexpr int work[] = {700, 1000, 1300, 1700, 2200};
		quote.requiredWork = WORK_SCALE * detail::balanceAt(*town.cb, "jurisdictionWork", index, work[index]);
		quote.cost[GameResID::GOLD] = detail::balanceAt(*town.cb, "jurisdictionGold", index, 2500 << index);
		quote.jurisdictionRadiusIncrease = 1;
	}
	else if(type == ProjectType::FORTIFICATIONS)
	{
		quote.targetLevel = town.cb->getGovernorDevelopmentLevel(town.id) + 1;
		if(!town.hasFort() || quote.targetLevel > maximumLevel(town, type))
			return std::nullopt;
		const size_t index = quote.targetLevel - 1;
		static constexpr int work[] = {900, 1400, 2000, 2800};
		static constexpr int wood[] = {5, 10, 20, 30};
		quote.requiredWork = WORK_SCALE * detail::balanceAt(*town.cb, "fortWork", index, work[index]);
		quote.cost[GameResID::GOLD] = detail::balanceAt(*town.cb, "fortGold", index, 3500 << index);
		quote.cost[GameResID::WOOD] = detail::balanceAt(*town.cb, "fortWood", index, wood[index]);
		quote.cost[GameResID::ORE] = detail::balanceAt(*town.cb, "fortOre", index, 10 * quote.targetLevel);
		if(canWorkOnProject(town))
			quote.cost[GameResID::ORE] = std::max(0, quote.cost[GameResID::ORE]
				- quarryConstructionOreDiscount(town, currentLevel(town, ProjectType::STONE_QUARRY)));
		quote.cost = applyForestryConstructionDiscount(town, quote.cost);
		quote.fortificationHpIncrease = detail::balance(*town.cb, "fortHpPerGrade", 50);
	}
	else if(type == ProjectType::SPELL_RESEARCH)
	{
		if(!eligibleResearchSpell(town, spell))
			return std::nullopt;
		quote.targetLevel = town.cb->getSpellLevel(spell);
		quote.requiredWork = WORK_SCALE * (detail::balance(*town.cb, "researchBaseWork", 300)
			+ static_cast<int64_t>(detail::balance(*town.cb, "researchLevelWork", 200)) * (quote.targetLevel - 1));
		if(!affordableRepresentation(quote.cost, GameResID::GOLD,
			static_cast<int64_t>(detail::balance(*town.cb, "researchGoldPerLevel", 1000)) * quote.targetLevel))
			return std::nullopt;
		const int64_t rare = static_cast<int64_t>(detail::balance(*town.cb, "researchRarePerLevel", 1)) * (quote.targetLevel - 1);
		for(const auto resource : {GameResID::MERCURY, GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS})
			if(!affordableRepresentation(quote.cost, resource, rare))
				return std::nullopt;
	}
	else
		return std::nullopt;
	return quote;
}
}
