/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../entities/artifact/CartStores.h"
#include "../mapObjects/CGHeroInstance.h"
void GameStatePackVisitor::visitSetCartStores(SetCartStores & pack)
{
	const auto * hero = gs.getHero(pack.hero);
	auto * cart = gs.getArtInstance(pack.artifact);
	if(!hero || !cart || newHorizonsCartStores::equippedCart(hero) != cart)
		throw std::runtime_error("Ammo Cart Stores require the hero's equipped Cart");
	if(pack.stores < 0 || pack.stores > newHorizonsCartStores::maxCartStores(hero))
		throw std::runtime_error("Ammo Cart Stores exceed the Cart's capacity");
	cart->setSavedCartStores(pack.stores);
}
