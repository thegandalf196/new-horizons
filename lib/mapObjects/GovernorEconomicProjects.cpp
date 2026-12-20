/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectExpansion.h"
#include "GovernorProjectBalance.h"
#include "CGTownInstance.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"

namespace newHorizonsGovernors
{
namespace
{
int taxGoldPerRank(const IGameInfoCallback & callback)
{
	return detail::balance(callback, "taxReformGoldPerRank", 100);
}

int exchangeMarkets(const IGameInfoCallback & callback)
{
	return detail::balance(callback, "commodityExchangeMarkets", 1);
}
}

int64_t taxReformDailyGold(const CGTownInstance & town)
{
	return static_cast<int64_t>(activeExpansionRank(town, ProjectType::TAX_REFORM)) * taxGoldPerRank(*town.cb);
}

int dailyBuildingOrderCap(const CGTownInstance & town)
{
	const int ordinary = town.cb->getSettings().getInteger(EGameSettings::TOWNS_BUILDINGS_PER_TURN_CAP);
	return ordinary + std::min(1, weeklyAllowanceRemaining(town, ProjectType::PUBLIC_WORKS));
}

bool nextBuildingUsesPublicWorks(const CGTownInstance & town)
{
	return town.built >= town.cb->getSettings().getInteger(EGameSettings::TOWNS_BUILDINGS_PER_TURN_CAP)
		&& town.built < dailyBuildingOrderCap(town);
}

int commodityExchangeMarkets(const CGTownInstance & town)
{
	return town.hasBuiltResourceMarketplace() && activeExpansionRank(town, ProjectType::COMMODITY_EXCHANGE) > 0
		? exchangeMarkets(*town.cb) : 0;
}
}

namespace newHorizonsGovernors::detail
{
std::optional<ProjectQuote> economicProjectQuote(const CGTownInstance & town, ProjectType type)
{
	if(type == ProjectType::COMMODITY_EXCHANGE && !town.hasBuiltResourceMarketplace())
		return std::nullopt;
	auto quote = expansionRankQuote(town, type);
	if(!quote)
		return std::nullopt;
	const auto suffix = std::string("\nRequires the governor within this district.");
	if(type == ProjectType::TAX_REFORM)
	{
		const int perRank = taxGoldPerRank(*town.cb);
		quote->dailyIncomeIncrease[GameResID::GOLD] = perRank;
		quote->effectDescription = "Tax Reform income " + std::to_string(perRank * (quote->targetLevel - 1)) + " -> "
			+ std::to_string(perRank * quote->targetLevel) + " Gold per eligible dawn, on its own income line before the income handicap."
			+ suffix;
	}
	else if(type == ProjectType::PUBLIC_WORKS)
	{
		const int orders = balance(*town.cb, "publicWorksOrdersPerWeek", 1);
		quote->effectDescription = "Permits " + std::to_string(orders)
			+ " extra ordinary building order per calendar week in this town, at normal prices and prerequisites."
			" An unused order expires when the week ends." + suffix;
	}
	else
	{
		const int markets = exchangeMarkets(*town.cb);
		quote->effectDescription = "Resource trades at this town's Marketplace are quoted as if you owned "
			+ std::to_string(markets) + (markets == 1 ? " more Marketplace" : " more Marketplaces")
			+ ". The usual rate cap and rounding apply; other towns, artifacts and creatures are unchanged." + suffix;
	}
	return quote;
}
}
