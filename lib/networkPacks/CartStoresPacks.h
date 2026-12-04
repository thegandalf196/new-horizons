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
	ObjectInstanceID foundryTown = ObjectInstanceID::NONE;
	int foundryWeek = -1;
	int foundrySpentBefore = 0;

	void validateFoundrySource() const
	{
		if(foundryTown == ObjectInstanceID::NONE ? foundryWeek != -1 || foundrySpentBefore != 0
			: foundryTown.getNum() < 0 || foundryWeek < 0 || foundrySpentBefore < 0 || foundrySpentBefore >= 5)
			throw std::runtime_error("Invalid Foundry source in Ammo Cart Stores packet");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_CART_STORES))
			throw std::runtime_error("Ammo Cart Stores require the Cart Stores save format");
		const bool supportsFoundry = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES);
		if(h.saving)
		{
			validateFoundrySource();
			if(!supportsFoundry && foundryTown != ObjectInstanceID::NONE)
				throw std::runtime_error("Foundry refills require the terrain project prototype save format");
		}
		h & hero;
		h & artifact;
		h & stores;
		if(supportsFoundry)
		{
			h & foundryTown;
			h & foundryWeek;
			h & foundrySpentBefore;
		}
		else if(!h.saving)
		{
			foundryTown = ObjectInstanceID::NONE;
			foundryWeek = -1;
			foundrySpentBefore = 0;
		}
		validateFoundrySource();
		if(stores < 0 || stores > newHorizonsCartStores::MAX_SAVED_STORES)
			throw std::runtime_error("Invalid Ammo Cart Stores packet");
	}
};
