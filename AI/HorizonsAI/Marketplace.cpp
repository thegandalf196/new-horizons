/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Marketplace.h"
#include "TownPlan.h"
#include "../HorizonsBattleAI/PlayLevels.h"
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
	const ResourceSet & keep, const std::vector<GameResID> & tradeable, const MarketQuote & quote, bool part)
{
	const GameResID gold = GameResID::GOLD;
	std::map<GameResID,int> spare;
	std::vector<GameResID> missing;
	for(const auto resource : tradeable)
	{
		if(cost[resource] > treasury[resource])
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
			if(!best && part)
				break;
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

/// Sends the first exchange of the plan. A pair already sent this turn was refused or did not help: then nothing is sent.
bool sendFirst(CCallback & cb, const CGTownInstance & town, const OwnMarket & market, const std::vector<Exchange> & plan,
	BuildingID purpose, std::set<std::pair<ObjectInstanceID,int>> & attempts)
{
	const auto key = [&](const Exchange & step) { return std::pair(market.place->id, -2000 - step.sell.getNum() * 64 - step.buy.getNum()); };
	if(std::ranges::any_of(plan, [&](const Exchange & step) { return attempts.contains(key(step)); }))
		return false;
	const auto & step = plan.front();
	attempts.insert(key(step));
	logAi->debug("HorizonsAI town %d trades %d of resource %d for %d of resource %d towards building %d",
		town.id.getNum(), step.units, step.sell.getNum(), step.received, step.buy.getNum(), purpose.getNum());
	cb.trade(market.place->id, EMarketMode::RESOURCE_RESOURCE, TradeItemSell(step.sell), TradeItemBuy(step.buy), step.units);
	return true;
}
}

std::optional<OwnMarket> openMarket(CCallback & cb, const CGTownInstance & preferred)
{
	const auto * place = ownMarket(cb, preferred);
	if(!place)
		return std::nullopt;
	OwnMarket market{place, {}, {}};
	for(const auto & item : place->availableItemsIds(EMarketMode::RESOURCE_RESOURCE))
		market.goods.push_back(item.as<GameResID>());
	// An offer counts the player's markets each time it is asked for, and it holds until the next command.
	const auto rates = std::make_shared<std::map<std::pair<GameResID,GameResID>,std::optional<MarketRate>>>();
	market.quote = [place, rates](GameResID sell, GameResID buy) -> std::optional<MarketRate>
	{
		const auto [known, asked] = rates->try_emplace({sell, buy});
		MarketRate rate;
		if(asked && sell != buy && place->getOffer(sell.getNum(), buy.getNum(), rate.give, rate.receive, EMarketMode::RESOURCE_RESOURCE))
			known->second = rate;
		return known->second;
	};
	return market;
}

bool tradeForBuilding(CCallback & cb, const CGTownInstance & town, int reserve,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, TownLedger & ledger)
{
	const auto market = openMarket(cb, town);
	if(!market)
		return false;
	const auto & tradeable = market->goods;
	// The towns are asked after every step a hero takes. A treasury that offered no trade this
	// turn will not offer one until it changes, so the build order is not walked again for it.
	const auto treasury = cb.getResourceAmount();
	uint64_t seen = 0;
	for(const auto resource : tradeable)
		seen = seen * 1000003u + static_cast<uint64_t>(treasury[resource]);
	const std::pair<ObjectInstanceID,int> fruitless(town.id, -3000 - static_cast<int>(seen % 1000000007u));
	if(attempts.contains(fruitless))
		return false;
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
		if(ledger.goal && (!candidate.towardsHall || ledger.goal->urgent))
			for(const auto resource : tradeable)
			{
				const int held = ledger.goal->held[resource] - (ledger.goal->includes(town, candidate.id) ? cost[resource] : 0);
				keep[resource] = resource == GameResID(GameResID::GOLD) ? keep[resource] + std::max(0, held) : std::max(keep[resource], held);
			}
		plan = planExchanges(treasury, cost, keep, tradeable, market->quote);
		wish = candidate;
		if(!plan.empty())
			break;
	}
	if(plan.empty())
	{
		attempts.insert(fruitless);
		return false;
	}
	if(sendFirst(cb, town, *market, plan, wish.id, attempts))
		return true;
	attempts.insert(fruitless);
	return false;
}

bool tradeForDwelling(CCallback & cb, const CGTownInstance & town, int reserve,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, const TownLedger & ledger)
{
	const auto & goal = ledger.goal;
	const auto market = goal && goal->town == &town ? openMarket(cb, town) : std::nullopt;
	if(!market || !playLevel(cb).tradesAhead)
		return false;
	auto keep = goal->kept;
	keep[GameResID::GOLD] += reserve;
	const auto plan = planExchanges(cb.getResourceAmount(), goal->held, keep, market->goods, market->quote, true);
	return !plan.empty() && sendFirst(cb, town, *market, plan, goal->dwelling, attempts);
}
}
