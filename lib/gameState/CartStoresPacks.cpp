/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../entities/artifact/CartStores.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorFoundry.h"
#include "../mapObjects/GovernorResearch.h"
#include "../mapping/CMap.h"
namespace
{
void consumeFoundryBudget(CGameState & state, const CGHeroInstance & hero, const CArtifactInstance & cart, const SetCartStores & pack)
{
	using namespace newHorizonsGovernors;
	const auto * town = state.getTown(pack.foundryTown);
	if(!town || !town->getOwner().isValidPlayer() || town->getOwner() != hero.getOwner()
		|| (&hero != town->getVisitingHero() && &hero != town->getGarrisonHero()) || !isServing(*town)
		|| foundryWeek(state.getCalendar()) != pack.foundryWeek)
		throw std::runtime_error("Foundry refills require current service and an owned resident hero");

	auto & map = state.getMap();
	const int delta = pack.stores - newHorizonsCartStores::storesOf(cart, &hero);
	if(map.governorFoundryStoresUsed(town->id, pack.foundryWeek) != pack.foundrySpentBefore
		|| delta <= 0 || delta > foundryStoresRemaining(*town))
		throw std::runtime_error("Stale or exhausted Foundry refill");
	map.spendGovernorFoundryStores(town->id, pack.foundryWeek, delta);
}
}

void GameStatePackVisitor::visitSetCartStores(SetCartStores & pack)
{
	const auto * hero = gs.getHero(pack.hero);
	auto * cart = gs.getArtInstance(pack.artifact);
	pack.validateFoundrySource();
	if(!hero || !cart || newHorizonsCartStores::equippedCart(hero) != cart)
		throw std::runtime_error("Ammo Cart Stores require the hero's equipped Cart");
	if(pack.stores < 0 || pack.stores > newHorizonsCartStores::maxCartStores(hero))
		throw std::runtime_error("Ammo Cart Stores exceed the Cart's capacity");
	if(pack.foundryTown != ObjectInstanceID::NONE)
		consumeFoundryBudget(gs, *hero, *cart, pack);
	cart->setSavedCartStores(pack.stores);
}
