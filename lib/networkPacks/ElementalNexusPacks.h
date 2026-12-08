/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "NetPacksBase.h"
#include "../mapObjects/ElementalNexus.h"

/// Server-authored change of a Conflux town's Elemental Nexus growth mode.
struct DLL_LINKAGE SetElementalNexusMode : CPackForClient
{
	ObjectInstanceID town = ObjectInstanceID::NONE;
	PlayerColor owner = PlayerColor::NEUTRAL;
	newHorizonsElementalNexus::State before;
	newHorizonsElementalNexus::State after;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_ELEMENTAL_NEXUS))
			throw std::runtime_error("Elemental Nexus updates require the Elemental Nexus save format");
		h & town;
		h & owner;
		h & before;
		h & after;
	}
};

/// Player request to change the Elemental Nexus mode; the server validates it.
struct DLL_LINKAGE ChangeElementalNexusMode : CPackForServer
{
	ObjectInstanceID town = ObjectInstanceID::NONE;
	newHorizonsElementalNexus::Mode mode = newHorizonsElementalNexus::Mode::RAINBOW;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_ELEMENTAL_NEXUS))
			throw std::runtime_error("Elemental Nexus requests require the Elemental Nexus save format");
		h & static_cast<CPackForServer &>(*this);
		h & town;
		h & mode;
		if(!newHorizonsElementalNexus::validModeValue(static_cast<int>(mode)))
			throw std::runtime_error("Unknown Elemental Nexus mode");
	}
};
