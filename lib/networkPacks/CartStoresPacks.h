/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NetPacksBase.h"
#include "../constants/EntityIdentifiers.h"
#include "../entities/artifact/CartStores.h"

/// Authoritative Stores of a hero's equipped Ammo Cart, after a battle or a refill.
struct DLL_LINKAGE SetCartStores : CPackForClient
{
	ObjectInstanceID hero;
	ArtifactInstanceID artifact;
	int8_t stores = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_CART_STORES))
			throw std::runtime_error("Ammo Cart Stores require the Cart Stores save format");
		h & hero;
		h & artifact;
		h & stores;
		if(stores < 0 || stores > newHorizonsCartStores::MAX_SAVED_STORES)
			throw std::runtime_error("Invalid Ammo Cart Stores packet");
	}
};
