/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>
#include <optional>

class CArtifact;
class CArtifactInstance;
class CGHeroInstance;

/// Ammo Cart Stores: per-instance charges which gate only the Cart's faction
/// benefit. Ordinary unlimited ammunition never depends on Stores. Every Cart
/// rule, presentation and AI valuation reads Stores through this interface.
namespace newHorizonsCartStores
{
/// Stores a Cart holds without capacity rules.
constexpr int BASE_CAPACITY = 3;
/// Gold for each Store bought at a friendly Blacksmith.
constexpr int REFILL_GOLD_PER_STORE = 300;
/// Extra Stores with the Quartermaster perk Well-Stocked.
constexpr int WELL_STOCKED_EXTRA_STORES = 1;
/// Bound for every saved Stores value, above any capacity rule.
constexpr int8_t MAX_SAVED_STORES = 15;

DLL_LINKAGE bool isCart(const CArtifact * type);
/// The Cart in the hero's Ammo Cart slot, or nullptr.
DLL_LINKAGE const CArtifactInstance * equippedCart(const CGHeroInstance * hero);
/// Capacity of a Cart held by this hero. The single extension point for capacity rules.
DLL_LINKAGE int maxCartStores(const CGHeroInstance * hero);
/// Stores of a Cart for its holder: a full Cart resolves to the holder's capacity,
/// and a transferred Cart keeps its count up to that capacity.
DLL_LINKAGE int storesOf(const CArtifactInstance & cart, const CGHeroInstance * holder);
/// Stores of the hero's equipped Cart, or 0 without a Cart.
DLL_LINKAGE int cartStores(const CGHeroInstance * hero);
/// The faction benefit's only Stores gate: an equipped Cart with at least one Store.
DLL_LINKAGE bool hasCartStores(const CGHeroInstance * hero);
/// Gold for one Store bought by this hero. The extension point for refill prices.
DLL_LINKAGE int refillGoldPerStore(const CGHeroInstance * hero);

struct RefillQuote
{
	int stores = 0;
	int gold = 0;
};
/// Stores this hero can buy now, bounded by the missing Stores and the available Gold.
DLL_LINKAGE RefillQuote refillQuote(const CGHeroInstance * hero, int64_t availableGold);
/// The equipped Cart's Stores after its hero fights one battle; nullopt without a Cart.
/// The battle that uses the last Store keeps the benefit, because consumption follows the battle.
/// With Forager, a Cart left empty by a won battle regains one Store.
DLL_LINKAGE std::optional<int> storesAfterBattle(const CGHeroInstance * hero, bool wonBattle = false);
}
