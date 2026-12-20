/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"

class CMap;

namespace newHorizonsGovernors
{
DLL_LINKAGE bool isSaltedGround(const CGTownInstance & town, const int3 & tile);
DLL_LINKAGE bool landProjectType(ProjectType type);
DLL_LINKAGE int saltGrowthCapacity(int rank);
DLL_LINKAGE int maximumLandOrderTiles(const CGTownInstance & town, ProjectType type);
DLL_LINKAGE std::vector<int3> eligibleGovernorLandTiles(const CGTownInstance & town, ProjectType type);
/// Nearest eligible tiles up to the established program rank, in canonical save order.
DLL_LINKAGE std::vector<int3> automaticGovernorLandTiles(const CGTownInstance & town, ProjectType type);
DLL_LINKAGE std::optional<ProjectQuote> landProjectQuote(const CGTownInstance & town, ProjectType type, const std::vector<int3> & tiles);
DLL_LINKAGE std::optional<ProjectQuote> futureLandOrderQuote(const CGTownInstance & town, ProjectType type,
	const std::vector<int3> & tiles, int programRank);
bool canAdvanceLandProject(const CGTownInstance & town, const ProjectState & project);
void applyLandProject(CMap & map, const CGTownInstance & town, const ProjectState & project);
int saltedGroundGrowth(const CGTownInstance & town, CreatureID creature);
}
