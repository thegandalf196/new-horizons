/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/ResourceSet.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <functional>
#include <optional>
#include <set>
#include <vector>

class CCallback;
class CGTownInstance;

namespace horizons
{
class TownLedger;
/// One exchange at a marketplace: `units` of `sell` are handed over for `received` of `buy`.
struct Exchange
{
	GameResID sell, buy;
	int units = 0;
	int received = 0;
};
/// The market's quote for a pair: how many of the first resource it takes for how many of the second.
struct MarketRate
{
	int give = 0;
	int receive = 0;
};
using MarketQuote = std::function<std::optional<MarketRate>(GameResID sell, GameResID buy)>;

/// The exchanges that make `cost` payable from `treasury`. Only the missing non-gold resources are
/// bought. A resource is sold only from what remains after `cost` and after `keep`, the stock other
/// plans count on (for gold, the hall reserve). Empty when nothing is missing, when gold itself is
/// short, or when the surplus cannot cover the whole shortfall: half a purchase helps nobody.
DLL_LINKAGE std::vector<Exchange> planExchanges(const ResourceSet & treasury, const ResourceSet & cost,
	const ResourceSet & keep, const std::vector<GameResID> & tradeable, const MarketQuote & quote);

/// Sends the next exchange towards the building `town` wants most but cannot pay in resources.
/// Uses the player's own marketplace at the rates and through the command any player gets. Each
/// pair of resources is traded at most once a turn, so a refused exchange is not sent again.
DLL_LINKAGE bool tradeForBuilding(CCallback & cb, const CGTownInstance & town, int reserve,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, TownLedger & ledger);
}
