/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../mapObjects/GovernorProjectState.h"

#include <map>

namespace newHorizonsGovernors
{
struct GovernorAdministrationState
{
	std::map<ObjectInstanceID, ProjectState> projects;
	std::map<ObjectInstanceID, int> developmentLevels;
	std::map<ObjectInstanceID, int> lastServiceDays;
	std::map<ProjectTrackKey, int> trackRanks;
	std::map<int3, ObjectInstanceID> saltedGround;
	std::map<ProjectTrackKey, ProjectFocus> trackFocus;

	bool empty() const
	{
		return projects.empty() && developmentLevels.empty() && lastServiceDays.empty()
			&& trackRanks.empty() && saltedGround.empty() && trackFocus.empty();
	}

	template<typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS)
			&& (!trackRanks.empty() || !saltedGround.empty() || !trackFocus.empty()))
			throw std::runtime_error("Governor project tracks require the five-rank project format");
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
	}
};
}
