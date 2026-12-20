/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "EstatesArtifactQuote.h"
#include "../constants/EntityIdentifiers.h"
#include <vstd/RNG.h>
#include <cstddef>
#include <vector>

class Calendar;
class CGHeroInstance;
class IGameInfoCallback;
class JsonNode;

namespace newHorizonsHouseOfWisdom
{
inline constexpr std::size_t INITIAL_STOCK_SIZE = 6;
/// No discount source, alone or combined, takes more than this share off a scroll.
inline constexpr int MAXIMUM_DISCOUNT_PERCENT = 90;
DLL_LINKAGE bool candidate(const JsonNode & magicRules, SpellID spell, const IGameInfoCallback & callback);
DLL_LINKAGE std::vector<SpellID> candidates(const JsonNode & magicRules, const IGameInfoCallback & callback);
/// Draws up to INITIAL_STOCK_SIZE distinct candidates. The initial stock and every
/// monthly refresh use this one draw.
DLL_LINKAGE std::vector<SpellID> drawStock(const JsonNode & magicRules, const IGameInfoCallback & callback, vstd::RNG & rng);
/// True on the first day of a calendar month that has not produced the stock yet.
DLL_LINKAGE bool refreshDue(int32_t lastRefreshMonth, const Calendar & calendar);

/// Gold after taking discountPercent (clamped to 0..MAXIMUM_DISCOUNT_PERCENT) off baseGold.
/// The discount rounds down, so the price rounds up.
DLL_LINKAGE TResource discountedGold(TResource baseGold, int discountPercent);
/// The authoritative price of one House of Wisdom scroll for the buying hero. The
/// storefront, the server validator and the AI all call it. Discounts never stack:
/// the buyer pays the cheaper of Elandris's Connoisseur of Ancient Tomes price and the
/// Estates quote (Hoarder), and Hoarder is neither quoted nor spent unless it is strictly
/// cheaper. The price never falls below 10% of the base price.
DLL_LINKAGE newHorizonsEstates::ArtifactPurchaseQuote scrollQuote(const SpellID & spell, const CGHeroInstance * buyer,
	bool hoarderReserved = false);
}
