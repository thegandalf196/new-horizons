/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NetPacksBase.h"
#include "../constants/EntityIdentifiers.h"

/// Retired Ammo Cart Stores update. Stores and the Foundry's weekly Stores were removed;
/// nothing sends this packet any more. The type stays registered (id 320) so streams
/// written by older builds still deserialize; applying it changes nothing.
struct DLL_LINKAGE SetCartStores : CPackForClient
{
	/// Largest Stores count an older build could write.
	static constexpr int8_t MAX_LEGACY_STORES = 15;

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
		if(stores < 0 || stores > MAX_LEGACY_STORES)
			throw std::runtime_error("Invalid Ammo Cart Stores packet");
	}
};
