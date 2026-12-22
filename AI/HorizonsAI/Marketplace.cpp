/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Marketplace.h"
#include "TownPlan.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/IMarket.h"
#include "../../lib/networkPacks/TradeItem.h"

namespace horizons
{
std::vector<Exchange> planExchanges(const ResourceSet & treasury, const ResourceSet & cost,
	const ResourceSet & keep, const std::vector<GameResID> & tradeable, const MarketQuote & quote)
{
	const GameResID gold = GameResID::GOLD;
	if(cost[gold] > treasury[gold])
		return {};
	std::map<GameResID,int> spare;
	std::vector<GameResID> missing;
	for(const auto resource : tradeable)
	{
		if(cost[resource] > treasury[resource] && resource != gold)
			missing.push_back(resource);
		else
			spare[resource] = std::max(0, treasury[resource] - cost[resource] - keep[resource]);
	}
	std::vector<Exchange> plan;
	for(const auto wanted : missing)
	{
		int shortfall = cost[wanted] - treasury[wanted];
		while(shortfall > 0)
		{
			// Sell what buys the most of the shortfall; gold only when no other stock does as well.
			std::optional<Exchange> best;
			for(const auto & [source, amount] : spare)
			{
				const auto rate = quote(source, wanted);
				if(!rate || rate->give <= 0 || rate->receive <= 0)
					continue;
				const int lots = std::min(amount / rate->give, (shortfall + rate->receive - 1) / rate->receive);
				if(lots <= 0)
					continue;
				const Exchange offer{source, wanted, lots * rate->give, lots * rate->receive};
				if(!best || offer.received > best->received || (offer.received == best->received && best->sell == gold))
					best = offer;
			}
			if(!best)
				return {};
			spare[best->sell] -= best->units;
			shortfall -= best->received;
			plan.push_back(*best);
		}
	}
	return plan;
}

namespace
{
/// What all the player's open structures and waiting recruits cost together.
ResourceSet openNeeds(CCallback & cb, TownLedger & ledger)
{
	ResourceSet needs;
	for(const auto * town : cb.getTownsInfo())
	{
		for(const auto & entry : ledger.of(cb, *town).entries)
			if(!entry.grail && (entry.state == EBuildingState::ALLOWED || entry.state == EBuildingState::CANT_BUILD_TODAY))
				needs += entry.cost;
		for(const auto & [amount, creatures] : town->creatures)
			if(amount && !creatures.empty())
				needs += creatures.back().toCreature()->getFullRecruitCost() * static_cast<int>(amount);
	}
	return needs;
}

const CGTownInstance * ownMarket(CCallback & cb, const CGTownInstance & preferred)
{
	if(preferred.allowsTrade(EMarketMode::RESOURCE_RESOURCE))
		return &preferred;
	for(const auto * town : cb.getTownsInfo())
		if(town->allowsTrade(EMarketMode::RESOURCE_RESOURCE))
			return town;
	return nullptr;
}
}

bool tradeForBuilding(CCallback & cb, const CGTownInstance & town, int reserve,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, TownLedger & ledger)
{
	const auto * market = ownMarket(cb, town);
	if(!market)
		return false;
	std::vector<GameResID> tradeable;
	for(const auto & item : market->availableItemsIds(EMarketMode::RESOURCE_RESOURCE))
		tradeable.push_back(item.as<GameResID>());
	// The towns are asked after every step a hero takes. A treasury that offered no trade this
	// turn will not offer one until it changes, so the build order is not walked again for it.
	const auto treasury = cb.getResourceAmount();
	uint64_t seen = 0;
	for(const auto resource : tradeable)
		seen = seen * 1000003u + static_cast<uint64_t>(treasury[resource]);
	const std::pair<ObjectInstanceID,int> fruitless(town.id, -3000 - static_cast<int>(seen % 1000000007u));
	if(attempts.contains(fruitless))
		return false;
	// An offer counts the player's markets each time it is asked for, and it holds until the next command.
	std::map<std::pair<GameResID,GameResID>,std::optional<MarketRate>> rates;
	const auto quote = [market, &rates](GameResID sell, GameResID buy) -> std::optional<MarketRate>
	{
		const auto [known, asked] = rates.try_emplace({sell, buy});
		MarketRate rate;
		if(asked && sell != buy && market->getOffer(sell.getNum(), buy.getNum(), rate.give, rate.receive, EMarketMode::RESOURCE_RESOURCE))
			known->second = rate;
		return known->second;
	};
	// The first choice may be out of reach of today's stock while a lesser structure needs one
	// load of wood: go down the build order. Whatever the structures passed over cost stays kept.
	const auto needs = openNeeds(cb, ledger);
	BuildingWish wish;
	std::vector<Exchange> plan;
	for(const auto & candidate : blockedBuildings(cb, town, reserve, ledger))
	{
		const auto cost = town.getBuildingCost(candidate.id);
		auto keep = needs;
		for(const auto resource : tradeable)
			keep[resource] = std::max(0, keep[resource] - cost[resource]);
		// The reserve is the price of the next step towards a hall: that step may spend it.
		keep[GameResID::GOLD] = candidate.towardsHall ? 0 : reserve;
		plan = planExchanges(treasury, cost, keep, tradeable, quote);
		wish = candidate;
		if(!plan.empty())
			break;
	}
	if(plan.empty())
	{
		attempts.insert(fruitless);
		return false;
	}
	// A pair already sent this turn was refused or did not help: do not send it again.
	const auto key = [&](const Exchange & step) { return std::pair(market->id, -2000 - step.sell.getNum() * 64 - step.buy.getNum()); };
	for(const auto & step : plan)
		if(attempts.contains(key(step)))
		{
			attempts.insert(fruitless);
			return false;
		}
	const auto & step = plan.front();
	attempts.insert(key(step));
	logAi->debug("HorizonsAI town %d trades %d of resource %d for %d of resource %d towards building %d",
		town.id.getNum(), step.units, step.sell.getNum(), step.received, step.buy.getNum(), wish.id.getNum());
	cb.trade(market->id, EMarketMode::RESOURCE_RESOURCE, TradeItemSell(step.sell), TradeItemBuy(step.buy), step.units);
	return true;
}
}
