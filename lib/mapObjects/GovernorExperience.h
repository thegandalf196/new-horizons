/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>

class CGHeroInstance;
class CGTownInstance;

namespace newHorizonsGovernors
{
struct ServiceExperienceBreakdown
{
	int64_t base = 0;
	int64_t development = 0;
	int64_t specialization = 0;
	int64_t learning = 0;
	int64_t total = 0;
	bool usesTownDevelopment = false;
};

/// Returns the daily award before application of the map's hero level cap.
DLL_LINKAGE ServiceExperienceBreakdown serviceExperienceBreakdown(const CGTownInstance & town, const CGHeroInstance & hero);
}
