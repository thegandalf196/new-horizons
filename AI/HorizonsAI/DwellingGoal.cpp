/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "DwellingGoal.h"
#include "Marketplace.h"
#include "MatchPlan.h"
#include "TownPlan.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/NewHorizonsRecruitmentGrowth.h"

namespace horizons
{
bool DwellingGoal::includes(const CGTownInstance & where, BuildingID step) const
{
	return town == &where && vstd::contains(steps, step);
}

std::optional<int> firstPayableDay(const ResourceSet & treasury, const ResourceSet & income, int earliest, int latest,
	const std::function<ResourceSet(int)> & bill, const std::function<bool(const ResourceSet & stock, const ResourceSet & cost)> & trades)
{
	for(int day = earliest; day <= latest; ++day)
	{
		ResourceSet stock = income;
		stock *= day;
		stock += treasury;
		const auto cost = bill(day);
		if(stock.canAfford(cost) || trades(stock, cost))
			return day;
	}
	return std::nullopt;
}

ResourceSet heldBack(const ResourceSet & price, const ResourceSet & income, int days)
{
	ResourceSet held;
	for(const auto & resource : LIBRARY->resourceTypeHandler->getAllObjects())
		held[resource] = std::max(0, price[resource] - income[resource] * days);
	return held;
}

namespace
{
/// The troops the towns offer already, and those the next week adds.
struct TroopBill
{
	ResourceSet waiting, growing;
	int daysToGrowth = 0;

	explicit TroopBill(CCallback & cb)
	{
		const auto & calendar = cb.getCalendar();
		daysToGrowth = calendar.getDaysInWeek() - calendar.getDayOfWeek() + 1;
		const int percent = newHorizonsRecruitmentGrowth::percentage(cb.getSettings());
		for(const auto * town : cb.getTownsInfo())
			for(size_t row = 0; row < town->creatures.size(); ++row)
			{
				const auto & [amount, kinds] = town->creatures[row];
				if(kinds.empty())
					continue;
				const auto & price = kinds.back().toCreature()->getFullRecruitCost();
				waiting += price * static_cast<int>(amount);
				growing += price * static_cast<int>(newHorizonsRecruitmentGrowth::scale(town->getGrowthInfo(static_cast<int>(row)).unscaledGrowth(), percent));
			}
	}

	ResourceSet by(int day) const { return day >= daysToGrowth ? waiting + growing : waiting; }
};
}

std::optional<DwellingGoal> dwellingGoal(CCallback & cb, TownLedger & ledger, int hallReserve)
{
	const auto match = MatchPlan::read(cb);
	const auto & level = playLevel(cb);
	// The hero still has to fetch the creatures on the day before the fight.
	const int lastDay = match ? match->daysToFight() - 2 : -1;
	const auto * state = lastDay >= 0 && level.dwellingDays > 0 ? cb.getPlayerState(*cb.getPlayerID()) : nullptr;
	if(!state)
		return std::nullopt;
	const auto treasury = cb.getResourceAmount();
	const auto income = state->dailyResourceIncome();
	const int percent = newHorizonsRecruitmentGrowth::percentage(cb.getSettings());
	const TroopBill troops(cb);

	std::optional<DwellingGoal> best;
	double bestWorth = 0;
	for(const auto * town : cb.getTownsInfo())
	{
		const auto market = level.tradesAhead ? openMarket(cb, *town) : std::nullopt;
		const auto & ways = ledger.of(cb, *town).dwellings;
		// What the other dwellings of the town require is no surplus.
		const auto others = [&ways](BuildingID chosen)
		{
			ResourceSet needs;
			for(const auto & way : ways)
				if(way.dwelling != chosen)
					for(const auto & resource : LIBRARY->resourceTypeHandler->getAllObjects())
						needs[resource] = std::max(needs[resource], way.price[resource]);
			needs[GameResID::GOLD] = 0;
			return needs;
		};
		const auto trades = [&market](const ResourceSet & kept, const ResourceSet & stock, const ResourceSet & cost)
		{
			return market && !planExchanges(stock, cost, kept, market->goods, market->quote).empty();
		};
		for(const auto & way : ways)
		{
			const auto row = static_cast<size_t>(way.dwelling.getNum() - BuildingID::DWELL_LVL_1);
			const auto & kinds = town->getTown()->creatures.at(row);
			if(kinds.empty())
				continue;
			const auto * creature = kinds.front().toCreature();
			const int count = static_cast<int>(newHorizonsRecruitmentGrowth::scale(town->creatureBaseGrowth(creature->getId()), percent));
			const auto price = way.price + creature->getFullRecruitCost() * count;
			const auto bill = [&](int day)
			{
				auto sum = price + troops.by(day);
				sum[GameResID::GOLD] += hallReserve;
				return sum;
			};
			const int earliest = static_cast<int>(way.steps.size()) - (way.builtToday ? 0 : 1);
			const auto days = firstPayableDay(treasury, income, earliest, std::min(level.dwellingDays, lastDay), bill,
				[&, kept = others(way.dwelling)](const ResourceSet & stock, const ResourceSet & cost) { return trades(kept, stock, cost); });
			if(!days)
				continue;
			const int harvests = *days < troops.daysToGrowth && troops.daysToGrowth < match->daysToFight() ? 2 : 1;
			const double worth = static_cast<double>(harvests * count) * creature->getAIValue() / (*days + 1);
			if(worth <= bestWorth)
				continue;
			bestWorth = worth;
			best = DwellingGoal{town, way.dwelling, way.steps, *days, *days == lastDay, heldBack(price, income, *days), troops.by(*days) + others(way.dwelling)};
		}
	}
	return best;
}
}
