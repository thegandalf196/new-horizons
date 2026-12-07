/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../mapObjects/GovernorProjectState.h"

#include <map>

namespace newHorizonsGovernors
{
struct FoundryWeeklyUse
{
	int week = -1;
	int stores = 0;

	template<typename Handler> void serialize(Handler & h)
	{
		h & week;
		h & stores;
	}
};

/// Expansion projects record their spent weekly allowance in the same shape.
using WeeklyAllowanceUse = FoundryWeeklyUse;

struct GovernorAdministrationState
{
	std::map<ObjectInstanceID, ProjectState> projects;
	std::map<ObjectInstanceID, int> developmentLevels;
	std::map<ObjectInstanceID, int> lastServiceDays;
	std::map<ProjectTrackKey, int> trackRanks;
	std::map<int3, ObjectInstanceID> saltedGround;
	std::map<ProjectTrackKey, ProjectFocus> trackFocus;
	std::map<ObjectInstanceID, FoundryWeeklyUse> foundryWeeklyUses;
	/// Keyed by project type and town: Public Works, Armory Drills and Ossuary Rites.
	std::map<ProjectTrackKey, WeeklyAllowanceUse> weeklyAllowances;

	bool empty() const
	{
		return projects.empty() && developmentLevels.empty() && lastServiceDays.empty()
			&& trackRanks.empty() && saltedGround.empty() && trackFocus.empty() && foundryWeeklyUses.empty()
			&& weeklyAllowances.empty();
	}

	template<typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS)
			&& (!trackRanks.empty() || !saltedGround.empty() || !trackFocus.empty()))
			throw std::runtime_error("Governor project tracks require the five-rank project format");
		const bool supportsFoundry = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES);
		if(h.saving && !supportsFoundry && !foundryWeeklyUses.empty())
			throw std::runtime_error("Foundry weekly use requires the terrain project prototype save format");
		const bool supportsExpansion = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION);
		if(h.saving && !supportsExpansion && !weeklyAllowances.empty())
			throw std::runtime_error("Governor weekly allowances require the project expansion save format");
		h & projects;
		h & developmentLevels;
		h & lastServiceDays;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS))
		{
			h & trackRanks;
			h & saltedGround;
			h & trackFocus;
		}
		else if(!h.saving)
		{
			trackRanks.clear();
			saltedGround.clear();
			trackFocus.clear();
		}
		if(supportsFoundry)
			h & foundryWeeklyUses;
		else if(!h.saving)
			foundryWeeklyUses.clear();
		if(supportsExpansion)
			h & weeklyAllowances;
		else if(!h.saving)
			weeklyAllowances.clear();
	}
};
}
