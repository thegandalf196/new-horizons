/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjectFocus.h"
#include "GovernorProjectState.h"
#include <vector>
#include <string>

class CGTownInstance;

namespace newHorizonsGovernors
{
DLL_LINKAGE std::vector<ProjectFocus> factionProjectFocusChoices(const CGTownInstance & town, ProjectType type, int rank);
DLL_LINKAGE bool validFactionProjectFocus(const CGTownInstance & town, ProjectType type, int rank, ProjectFocus focus);
DLL_LINKAGE GameResID factionMysticPondDirectedResource(const CGTownInstance & town);
DLL_LINKAGE int factionFocusedResearchWorkBonusPercent(const CGTownInstance & town, SpellID spell);
DLL_LINKAGE std::string factionProjectFocusDescription(ProjectType type, ProjectFocus focus);
}
