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
/// Non-gold stock the player's other open structures and waiting recruits count on, and the gold
/// held back for the hall.
ResourceSet plannedNeeds(CCallback & cb, const CGTownInstance & builder, BuildingID wanted, bool towardsHall, int reserve)
{
	ResourceSet keep;
	for(const auto * town : cb.getTownsInfo())
	{
		for(const auto & [id, building] : town->getTown()->buildings)
		{
			if(building->mode != CBuilding::BUILD_NORMAL || town->hasBuilt(id) || (town == &builder && id == wanted))
				continue;
			const auto state = cb.canBuildStructure(town, id);
			if(state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES || state == EBuildingState::CANT_BUILD_TODAY)
				keep += town->getBuildingCost(id);
		}
		for(const auto & [amount, creatures] : town->creatures)
			if(amount && !creatures.empty())
				keep += creatures.back().toCreature()->getFullRecruitCost() * static_cast<int>(amount);
	}
	// The reserve is the price of the next step towards a hall: that step may spend it.
	keep[GameResID::GOLD] = towardsHall ? 0 : reserve;
	return keep;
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
	std::set<std::pair<ObjectInstanceID,int>> & attempts)
{
	const auto wish = blockedBuilding(cb, town, reserve);
	if(wish.id == BuildingID::NONE)
		return false;
	const auto * market = ownMarket(cb, town);
	if(!market)
		return false;
	std::vector<GameResID> tradeable;
	for(const auto & item : market->availableItemsIds(EMarketMode::RESOURCE_RESOURCE))
		tradeable.push_back(item.as<GameResID>());
	const auto quote = [market](GameResID sell, GameResID buy) -> std::optional<MarketRate>
	{
		MarketRate rate;
		if(sell == buy || !market->getOffer(sell.getNum(), buy.getNum(), rate.give, rate.receive, EMarketMode::RESOURCE_RESOURCE))
			return std::nullopt;
		return rate;
	};
	const auto plan = planExchanges(cb.getResourceAmount(), town.getBuildingCost(wish.id),
		plannedNeeds(cb, town, wish.id, wish.towardsHall, reserve), tradeable, quote);
	if(plan.empty())
		return false;
	// A pair already sent this turn was refused or did not help: do not send it again.
	const auto key = [&](const Exchange & step) { return std::pair(market->id, -2000 - step.sell.getNum() * 64 - step.buy.getNum()); };
	for(const auto & step : plan)
		if(attempts.contains(key(step)))
			return false;
	const auto & step = plan.front();
	attempts.insert(key(step));
	logAi->debug("HorizonsAI town %d trades %d of resource %d for %d of resource %d towards building %d",
		town.id.getNum(), step.units, step.sell.getNum(), step.received, step.buy.getNum(), wish.id.getNum());
	cb.trade(market->id, EMarketMode::RESOURCE_RESOURCE, TradeItemSell(step.sell), TradeItemBuy(step.buy), step.units);
	return true;
}
}
