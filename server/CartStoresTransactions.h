/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CGameHandler;
class CGHeroInstance;
class CGTownInstance;

/// Authoritative Ammo Cart Stores transitions. Shared rules live in
/// lib/entities/artifact/CartStores.h; every change reaches clients as SetCartStores.
namespace cartStoresTransactions
{
/// Each hero who fought the finished battle uses one Store of an equipped Cart;
/// the winner's Forager refills an emptied Cart with one Store.
void consumeAfterBattle(CGameHandler & handler, const CGHeroInstance * attacker, const CGHeroInstance * defender,
	const CGHeroInstance * winner = nullptr);
/// Validated paid refill in a friendly town with a Blacksmith; false after a complaint.
bool refill(CGameHandler & handler, const CGHeroInstance * hero, const CGTownInstance * town);
/// Distribute the town's remaining weekly Foundry supply to eligible resident carts.
void refillFromFoundry(CGameHandler & handler, const CGTownInstance & town);
}
