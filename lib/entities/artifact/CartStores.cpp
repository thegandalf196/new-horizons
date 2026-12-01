/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartStores.h"
#include "CArtifact.h"
#include "CArtifactInstance.h"
#include "../../mapObjects/CGHeroInstance.h"
#include <algorithm>

namespace newHorizonsCartStores
{
bool isCart(const CArtifact * type)
{
	return type && type->getWarMachine() == CreatureID::AMMO_CART;
}

const CArtifactInstance * equippedCart(const CGHeroInstance * hero)
{
	const auto * item = hero ? hero->getArt(ArtifactPosition::MACH2) : nullptr;
	return item && isCart(item->getType()) ? item : nullptr;
}

int maxCartStores(const CGHeroInstance *)
{
	// Capacity rules such as perks extend this single function.
	return BASE_CAPACITY;
}

int storesOf(const CArtifactInstance & cart, const CGHeroInstance * holder)
{
	const int capacity = maxCartStores(holder);
	const int saved = cart.getSavedCartStores();
	return saved == CArtifactInstance::FULL_CART_STORES ? capacity : std::min(saved, capacity);
}

int cartStores(const CGHeroInstance * hero)
{
	const auto * cart = equippedCart(hero);
	return cart ? storesOf(*cart, hero) : 0;
}

bool hasCartStores(const CGHeroInstance * hero)
{
	return cartStores(hero) >= 1;
}

int refillGoldPerStore(const CGHeroInstance *)
{
	// Refill price rules such as perks extend this single function.
	return REFILL_GOLD_PER_STORE;
}

RefillQuote refillQuote(const CGHeroInstance * hero, int64_t availableGold)
{
	const auto * cart = equippedCart(hero);
	if(!cart)
		return {};
	const int missing = maxCartStores(hero) - storesOf(*cart, hero);
	const int price = refillGoldPerStore(hero);
	if(missing <= 0 || price <= 0 || availableGold < price)
		return {};
	const int affordable = static_cast<int>(std::min<int64_t>(missing, availableGold / price));
	return {affordable, affordable * price};
}

std::optional<int> storesAfterBattle(const CGHeroInstance * hero)
{
	const auto * cart = equippedCart(hero);
	if(!cart)
		return std::nullopt;
	return std::max(0, storesOf(*cart, hero) - 1);
}
}
