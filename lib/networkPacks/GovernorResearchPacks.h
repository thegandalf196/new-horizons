/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#pragma once

#include "NetPacksBase.h"
#include "../ResourceSet.h"
#include "../mapObjects/GovernorResearchState.h"

/// Payment and the corresponding town project are committed in one update.
struct DLL_LINKAGE GovernorResearchChanged : CPackForClient
{
	ObjectInstanceID town;
	PlayerColor owner;
	newHorizonsGovernors::ResearchState before;
	newHorizonsGovernors::ResearchState after;
	ResourceSet cost;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH))
			throw std::runtime_error("Governor research update requires the research save format");
		h & town;
		h & owner;
		h & before;
		h & after;
		h & cost;
	}
};

struct DLL_LINKAGE CommissionGovernorResearch : CPackForServer
{
	ObjectInstanceID town;
	SpellID spell = SpellID::NONE;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH))
			throw std::runtime_error("Research commission requires the research save format");
		h & static_cast<CPackForServer &>(*this);
		h & town;
		h & spell;
	}
};
