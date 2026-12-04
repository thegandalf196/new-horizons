/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"

namespace newHorizonsGovernors
{
DLL_LINKAGE bool independentProjectTrack(ProjectType type);
DLL_LINKAGE int guardProgramCapacity(const CGTownInstance & town, ObjectInstanceID mine);
DLL_LINKAGE int researchProgramWorkBonusPercent(const CGTownInstance & town);
DLL_LINKAGE std::optional<ProjectQuote> programProjectQuote(const CGTownInstance & town, ProjectType type,
	ObjectInstanceID target);
}
