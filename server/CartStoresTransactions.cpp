/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartStoresTransactions.h"
#include "CGameHandler.h"
#include "../lib/CPlayerState.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/entities/artifact/CArtifactInstance.h"
#include "../lib/entities/artifact/CartStores.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/networkPacks/CartStoresPacks.h"

namespace cartStoresTransactions
{
namespace
{
void publishCartStores(CGameHandler & handler, const CGHeroInstance & hero, const CArtifactInstance & cart, int stores)
{
	SetCartStores pack;
	pack.hero = hero.id;
	pack.artifact = cart.getId();
	pack.stores = static_cast<int8_t>(stores);
	handler.sendAndApply(pack);
}
}

void consumeAfterBattle(CGameHandler & handler, const CGHeroInstance * attacker, const CGHeroInstance * defender,
	const CGHeroInstance * winner)
{
	for(const auto * hero : {attacker, defender})
	{
		const auto next = newHorizonsCartStores::storesAfterBattle(hero, hero && hero == winner);
		if(!next)
			continue;
		const auto * cart = newHorizonsCartStores::equippedCart(hero);
		if(*next != cart->getSavedCartStores())
			publishCartStores(handler, *hero, *cart, *next);
	}
}

bool refill(CGameHandler & handler, const CGHeroInstance * hero, const CGTownInstance * town)
{
	const auto * cart = newHorizonsCartStores::equippedCart(hero);
	if(!hero || !town || !cart)
		return !handler.complain("Refilling Cart Stores requires a hero with an equipped Cart in a town");
	if(handler.gameInfo().getPlayerRelations(town->getOwner(), hero->getOwner()) == PlayerRelations::ENEMIES)
		return !handler.complain("Cart Stores can be refilled only in a friendly town");
	if(!town->hasBuilt(BuildingID::BLACKSMITH))
		return !handler.complain("Refilling Cart Stores requires a Blacksmith");
	const auto gold = handler.gameInfo().getPlayerState(hero->getOwner())->resources[EGameResID::GOLD];
	const auto quote = newHorizonsCartStores::refillQuote(hero, gold);
	if(quote.stores <= 0)
		return !handler.complain("The Cart's Stores are full or the player cannot pay for one Store");
	const int next = newHorizonsCartStores::storesOf(*cart, hero) + quote.stores;
	handler.giveResource(hero->getOwner(), EGameResID::GOLD, -quote.gold);
	publishCartStores(handler, *hero, *cart, next);
	return true;
}
}
