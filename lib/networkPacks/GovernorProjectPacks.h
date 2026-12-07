/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "NetPacksBase.h"
#include "../mapObjects/GovernorProjectState.h"

struct DLL_LINKAGE GovernorProjectChanged : CPackForClient
{
	ObjectInstanceID town = ObjectInstanceID::NONE;
	PlayerColor owner = PlayerColor::NEUTRAL;
	newHorizonsGovernors::ProjectState before;
	newHorizonsGovernors::ProjectState after;
	ResourceSet cost;
	int64_t workAward = 0;
	int serviceDayBefore = 0;
	int serviceDayAfter = 0;
	bool completed = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS))
			throw std::runtime_error("Project updates require the Governors save format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS)
			&& (before.requiresProjectTracksFormat() || after.requiresProjectTracksFormat()))
			throw std::runtime_error("Project update requires the five-rank project format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES)
			&& (before.type == newHorizonsGovernors::ProjectType::FOUNDRY || after.type == newHorizonsGovernors::ProjectType::FOUNDRY))
			throw std::runtime_error("Foundry project update requires the terrain project prototype save format");
		if(h.saving)
		{
			newHorizonsGovernors::rejectUnsupportedProjectType(h, before.type);
			newHorizonsGovernors::rejectUnsupportedProjectType(h, after.type);
		}
		h & town;
		h & owner;
		h & before;
		h & after;
		h & cost;
		h & workAward;
		h & serviceDayBefore;
		h & serviceDayAfter;
		h & completed;
	}
};

struct DLL_LINKAGE CommissionGovernorProject : CPackForServer
{
	ObjectInstanceID town = ObjectInstanceID::NONE;
	newHorizonsGovernors::ProjectType type = newHorizonsGovernors::ProjectType::NONE;
	ObjectInstanceID target = ObjectInstanceID::NONE;
	SpellID spell = SpellID::NONE;
	std::vector<int3> targetTiles;
	newHorizonsGovernors::ProjectFocus focus = newHorizonsGovernors::ProjectFocus::NONE;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS))
			throw std::runtime_error("Project commissions require the Governors save format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS)
			&& (type > newHorizonsGovernors::ProjectType::MINE_GUARDS || !targetTiles.empty() || focus != newHorizonsGovernors::ProjectFocus::NONE))
			throw std::runtime_error("Project commission requires the five-rank project format");
		const bool supportsFoundry = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES);
		if(h.saving && !supportsFoundry && type == newHorizonsGovernors::ProjectType::FOUNDRY)
			throw std::runtime_error("Foundry project commission requires the terrain project prototype save format");
		if(h.saving)
			newHorizonsGovernors::rejectUnsupportedProjectType(h, type);
		h & static_cast<CPackForServer &>(*this);
		h & town;
		h & type;
		newHorizonsGovernors::rejectUnsupportedProjectType(h, type);
		if(!supportsFoundry && type == newHorizonsGovernors::ProjectType::FOUNDRY)
			throw std::runtime_error("Foundry project commission requires the terrain project prototype save format");
		h & target;
		h & spell;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS))
		{
			h & targetTiles;
			h & focus;
		}
	}
};

/// Spends part of a town's weekly expansion allowance: a Public Works order, an Armory drill,
/// a priority Caravan departure or Ossuary hit points. Sent only after the action is admitted.
struct DLL_LINKAGE GovernorAllowanceSpent : CPackForClient
{
	ObjectInstanceID town = ObjectInstanceID::NONE;
	newHorizonsGovernors::ProjectType type = newHorizonsGovernors::ProjectType::NONE;
	int32_t week = -1;
	int32_t amount = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION))
			throw std::runtime_error("Governor weekly allowances require the project expansion save format");
		h & town;
		h & type;
		h & week;
		h & amount;
	}
};
