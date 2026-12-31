/*
 * Part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "CGTownInstance.h"
#include "CGHeroInstance.h"
#include "ItemDay.h"
#include "NewHorizonsEstates.h"
#include "NewHorizonsEstatesPolicy.h"
#include "EstatesStewardship.h"
#include "GovernorResearch.h"
#include "GovernorHallEconomy.h"
#include "GovernorProjectBalance.h"
#include "GovernorTerrainEconomy.h"
#include "GovernorFactionProjects.h"
#include "GovernorProjectExpansion.h"
#include "TownIncomeBreakdown.h"
#include "TownSpecialization.h"
#include "../CPlayerState.h"
#include "../GameLibrary.h"
#include "../StartInfo.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/ResourceTypeHandler.h"
#include "../entities/building/CBuilding.h"
#include "../entities/faction/CTownHandler.h"

#include <optional>

namespace
{
bool isHall(BuildingID building)
{
	switch(building.toEnum())
	{
	case BuildingID::VILLAGE_HALL:
	case BuildingID::TOWN_HALL:
	case BuildingID::CITY_HALL:
	case BuildingID::CAPITOL:
		return true;
	default:
		return false;
	}
}

void scaleHallGold(const CGTownInstance & town, BuildingID building, ResourceSet & resources, const char * rule)
{
	if(isHall(building))
	{
		const int percent = newHorizonsGovernors::detail::balance(*town.cb, rule, 100);
		resources[EGameResID::GOLD] = vstd::divideAndCeil(
			static_cast<int64_t>(resources[EGameResID::GOLD]) * percent, 100);
	}
}

/// Production at the match's Hall rule, before the Stewardship perk.
ResourceSet hallScaledIncome(const CGTownInstance & town, BuildingID building)
{
	auto result = town.getTown()->buildings.at(building)->produce;
	scaleHallGold(town, building, result, "hallIncomePercent");
	return result;
}

int32_t stewardshipHallBonus(const CGTownInstance & town, BuildingID building, const ResourceSet & income)
{
	if(!isHall(building) || !town.getOwner().isValidPlayer())
		return 0;
	const auto * owner = town.cb->getPlayerState(town.getOwner(), false);
	return owner ? newHorizonsEstates::stewardshipHallGold(income[EGameResID::GOLD], *owner) : 0;
}
}

ResourceSet newHorizonsGovernors::buildingIncome(const CGTownInstance & town, BuildingID building)
{
	auto result = hallScaledIncome(town, building);
	result[EGameResID::GOLD] += stewardshipHallBonus(town, building, result);
	return result;
}

int32_t CGTownInstance::getStewardGoldBeforeHandicap(const CGHeroInstance * excluded) const
{
	if(!getOwner().isValidPlayer())
		return 0;
	if(newHorizonsGovernors::enabled(*cb) && !newHorizonsGovernors::isServing(*this))
		return 0;
	if(const auto * steward = newHorizonsEstates::townSteward(*this))
		return steward == excluded ? 0 : newHorizonsEstates::stewardGold(*steward);
	constexpr int32_t goldPerHero = 250;
	const auto qualifies = [this, excluded](const CGHeroInstance * hero)
	{
		return hero && hero != excluded && hero->getVisitedTown() == this && hero->getOwner() == getOwner()
			&& !newHorizonsEstates::usesRevisedPolicy(hero->getPerkState().getRules())
			&& hero->hasActivePerk("new-horizons:estates", "new-horizons:estates.stewardship");
	};
	const auto * visitor = getVisitingHero();
	const auto * garrison = getGarrisonHero();
	return (qualifies(visitor) ? goldPerHero : 0)
		+ (garrison != visitor && qualifies(garrison) ? goldPerHero : 0);
}

namespace
{
using namespace newHorizonsGovernors;

void recordIncome(std::vector<TownIncomeRow> * rows, TownIncomeSource source,
	const ResourceSet & amount, BuildingID building = BuildingID::NONE)
{
	if(rows && !amount.empty())
		rows->push_back({source, amount, building});
}

void recordScalarIncome(std::vector<TownIncomeRow> * rows, TownIncomeSource source,
	GameResID resource, int64_t amount)
{
	if(!rows || amount == 0)
		return;
	ResourceSet contribution;
	contribution[resource] = static_cast<TResource>(amount);
	recordIncome(rows, source, contribution);
}

ResourceSet accumulateTownIncome(const CGTownInstance & town, std::vector<TownIncomeRow> * rows)
{
	ResourceSet ret;
	std::optional<ResourceSet> bonus;
	if(rows)
		bonus.emplace();
	for(GameResID resource : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		const auto amount = town.valOfBonuses(BonusType::GENERATE_RESOURCE, BonusSubtypeID(resource));
		ret[resource] += amount;
		if(bonus)
			(*bonus)[resource] = amount;
	}
	if(bonus)
		recordIncome(rows, TownIncomeSource::TOWN_BONUS, *bonus);

	for(const auto & [building, definition] : town.getTown()->buildings)
	{
		BuildingID buildingUpgrade;
		for(const auto & [candidate, upgrade] : town.getTown()->buildings)
			if(upgrade->upgrade == building)
				buildingUpgrade = candidate;
		if(!town.hasBuilt(buildingUpgrade) && town.hasBuilt(building))
		{
			const auto amount = hallScaledIncome(town, building);
			ret += amount;
			recordIncome(rows, TownIncomeSource::BUILDING, amount, building);
			const auto stewardship = stewardshipHallBonus(town, building, amount);
			ret[EGameResID::GOLD] += stewardship;
			recordScalarIncome(rows, TownIncomeSource::STEWARDSHIP, GameResID::GOLD, stewardship);
		}
	}
	if(!town.getOwner().isValidPlayer())
		return ret;

	if(const auto specialty = newHorizonsTowns::specializationRule(town))
	{
		if(const int amount = specialty->activeDailyResource(); amount > 0)
		{
			ret[specialty->resource] += amount;
			recordScalarIncome(rows, TownIncomeSource::SPECIALIZATION, specialty->resource, amount);
		}
	}

	if(!town.getVisitingHero() && !town.getGarrisonHero())
	{
		const auto gold = town.cb->getPlayerState(town.getOwner())->valOfBonuses(BonusType::EMPTY_TOWN_GOLD);
		ret[EGameResID::GOLD] += gold;
		recordScalarIncome(rows, TownIncomeSource::TOWN_BONUS, GameResID::GOLD, gold);
	}

	const auto steward = town.getStewardGoldBeforeHandicap();
	ret[EGameResID::GOLD] += steward;
	recordScalarIncome(rows, enabled(*town.cb) ? TownIncomeSource::GOVERNOR : TownIncomeSource::STEWARD,
		GameResID::GOLD, steward);
	const auto terrain = terrainDailyIncome(town);
	ret[EGameResID::GOLD] += terrain.pastures + terrain.fishery;
	recordScalarIncome(rows, TownIncomeSource::PASTURES, GameResID::GOLD, terrain.pastures);
	recordScalarIncome(rows, TownIncomeSource::FISHERY, GameResID::GOLD, terrain.fishery);
	const auto taxes = taxReformDailyGold(town);
	ret[EGameResID::GOLD] += taxes;
	recordScalarIncome(rows, TownIncomeSource::TAX_REFORM, GameResID::GOLD, taxes);
	const auto sulfur = factionBrimstoneDailySulfurBonus(town);
	ret[EGameResID::SULFUR] += sulfur;
	recordScalarIncome(rows, TownIncomeSource::BRIMSTONE, GameResID::SULFUR, sulfur);

	std::optional<ResourceSet> beforeHandicap;
	if(rows)
		beforeHandicap = ret;
	const auto & playerSettings = town.cb->getPlayerSettings(town.getOwner());
	ret.applyHandicap(playerSettings->handicap.percentIncome);
	if(beforeHandicap)
		recordIncome(rows, TownIncomeSource::HANDICAP, ret - *beforeHandicap);
	return ret;
}
}

TResources CGTownInstance::dailyIncome() const
{
	return accumulateTownIncome(*this, nullptr);
}

newHorizonsGovernors::TownIncomeBreakdown newHorizonsGovernors::townIncomeBreakdown(const CGTownInstance & town)
{
	TownIncomeBreakdown breakdown;
	breakdown.total = accumulateTownIncome(town, &breakdown.rows);
	return breakdown;
}


int CGTownInstance::getMarketEfficiency() const
{
	if(!hasBuiltResourceMarketplace())
		return 0;

	const PlayerState *p = cb->getPlayerState(tempOwner);
	assert(p);

	int marketCount = p->valOfBonuses(BonusType::MARKETPLACE_ACCESS);
	const auto hasMerchantPrince = [this](const CGHeroInstance * hero)
	{
		return hero && hero->getVisitedTown() == this && hero->getOwner() == getOwner()
			&& !newHorizonsEstates::usesRevisedPolicy(hero->getPerkState().getRules())
			&& hero->hasActivePerk("new-horizons:estates", "new-horizons:estates.merchantPrince");
	};
	// The town receives two virtual Marketplaces, not two per resident holder.
	// Keep the ordinary Marketplace gate and every consuming offer's own cap.
	const int legacyBonus = hasMerchantPrince(getVisitingHero()) || hasMerchantPrince(getGarrisonHero()) ? 2 : 0;
	marketCount += std::max(legacyBonus, newHorizonsEstates::marketplaceBonus(*p));
	for(const auto * ownedTown : p->getTowns())
	{
		if(!ownedTown || !ownedTown->hasBuiltResourceMarketplace())
			continue;
		if(const auto specialty = newHorizonsTowns::specializationRule(*ownedTown);
			specialty && specialty->marketplaceCount > 0)
			marketCount += specialty->marketplaceCount;
	}

	return marketCount;
}

double CGTownInstance::getResourceExchangeEffectiveness(GameResID sell, GameResID buy) const
{
	// Commodity Exchange: this town's resource quotes count extra Marketplaces under the ordinary cap.
	if(const int extra = newHorizonsGovernors::commodityExchangeMarkets(*this))
		return std::min((getMarketEfficiency() + extra + 1.0) / 20.0, 0.5);
	return IMarket::getResourceExchangeEffectiveness(sell, buy);
}

namespace
{
/// The better of the two heroes in the town: their items do not add up.
void reduceByItems(const CGTownInstance & town, TResources & cost)
{
	int32_t change = 0;
	for(const auto * hero : {town.getVisitingHero(), town.getGarrisonHero()})
		if(hero && hero->getOwner() == town.getOwner() && hero->hasBonusOfType(BonusType::BUILDING_COST))
			change = std::min(change, newHorizonsItemDay::mapEffect(*hero, BonusType::BUILDING_COST));
	if(change >= 0)
		return;
	const int64_t kept = std::max(0, 100 + change);
	for(const auto resource : {EGameResID::GOLD, EGameResID::WOOD, EGameResID::ORE})
		if(cost[resource] > 0)
			cost[resource] = static_cast<TResource>((cost[resource] * kept + 99) / 100);
}
}

TResources CGTownInstance::getBuildingCost(const BuildingID & buildingID) const
{
	if (vstd::contains(getTown()->buildings, buildingID))
	{
		auto cost = getTown()->buildings.at(buildingID)->resources;
		scaleHallGold(*this, buildingID, cost, "hallCostPercent");
		cost = newHorizonsEstates::buildingCost(cost,
			newHorizonsEstates::townHasPerk(*this, "new-horizons:estates.architect"));
		reduceByItems(*this, cost);
		cost = newHorizonsGovernors::applyQuarryConstructionDiscount(*this, std::move(cost));
		cost = newHorizonsGovernors::applyForestryConstructionDiscount(*this, std::move(cost));
		if(const auto specialty = newHorizonsTowns::specializationRule(*this);
			specialty && specialty->constructionDiscountPercent > 0 && cost[EGameResID::GOLD] > 0)
		{
			const int remaining = std::max(0, 100 - specialty->constructionDiscountPercent);
			const int64_t base = cost[EGameResID::GOLD];
			cost[EGameResID::GOLD] = static_cast<TResource>(base / 100 * remaining + (base % 100 * remaining + 99) / 100);
		}
		return cost;
	}
	else
	{
		logGlobal->error("Town %s at %s has no possible building %d!", getNameTextID(), anchorPos().toString(), buildingID.toEnum());
		return TResources();
	}

}
