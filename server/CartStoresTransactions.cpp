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
#include "../lib/mapObjects/GovernorFoundry.h"
#include "../lib/mapObjects/GovernorResearch.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapping/CMap.h"
#include "../lib/networkPacks/CartStoresPacks.h"

#include <array>

namespace cartStoresTransactions
{
namespace
{
void publishCartStores(CGameHandler & handler, const CGHeroInstance & hero, const CArtifactInstance & cart, int stores,
	ObjectInstanceID foundry = ObjectInstanceID::NONE, int week = -1, int spent = 0)
{
	SetCartStores pack;
	pack.hero = hero.id;
	pack.artifact = cart.getId();
	pack.stores = static_cast<int8_t>(stores);
	pack.foundryTown = foundry;
	pack.foundryWeek = week;
	pack.foundrySpentBefore = spent;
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

void refillFromFoundry(CGameHandler & handler, const CGTownInstance & town)
{
	using namespace newHorizonsGovernors;
	if(!isServing(town))
		return;
	int remaining = foundryStoresRemaining(town);
	if(remaining <= 0)
		return;

	const auto week = foundryWeek(handler.gameInfo().getCalendar());
	int spent = handler.gameState().getMap().governorFoundryStoresUsed(town.id, week);
	std::array residents{town.getVisitingHero(), town.getGarrisonHero()};
	if(residents[0] == residents[1])
		residents[1] = nullptr;
	if(residents[0] && residents[1] && residents[1]->id < residents[0]->id)
		std::swap(residents[0], residents[1]);
	for(const auto * hero : residents)
	{
		if(remaining <= 0 || !hero || hero->getOwner() != town.getOwner())
			continue;
		const auto * cart = newHorizonsCartStores::equippedCart(hero);
		if(!cart)
			continue;
		const int current = newHorizonsCartStores::storesOf(*cart, hero);
		const int added = std::min(remaining, newHorizonsCartStores::maxCartStores(hero) - current);
		if(added <= 0)
			continue;
		publishCartStores(handler, *hero, *cart, current + added, town.id, week, spent);
		spent += added;
		remaining -= added;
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
