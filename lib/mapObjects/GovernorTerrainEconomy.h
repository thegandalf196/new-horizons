/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"
#include "../int3.h"

#include <span>

class CGHeroInstance;
class CGTownInstance;
class IGameInfoCallback;

namespace newHorizonsGovernors
{
/// Permanent land eligibility ignores passing heroes and the salted designation.
DLL_LINKAGE bool isFertileGovernorTile(const CGTownInstance & town, const int3 & position);
DLL_LINKAGE int terrainEligibleTiles(const CGTownInstance & town, ProjectType type);
DLL_LINKAGE int terrainProjectCapacity(int rank);
DLL_LINKAGE bool terrainProjectType(ProjectType type);
DLL_LINKAGE std::optional<ProjectQuote> terrainProjectQuote(const CGTownInstance & town, ProjectType type);

/// Pure pre-handicap projections, independent of the governor's present location.
DLL_LINKAGE int64_t pastureDailyGold(const CGTownInstance & town, int rank,
	std::span<const int3> additionalSalted = {}, std::span<const int3> additionallyReclaimed = {});
DLL_LINKAGE int64_t fisheryDailyGold(const CGTownInstance & town, int rank);
DLL_LINKAGE int quarryConstructionOreDiscount(const CGTownInstance & town, int rank);

struct TerrainDailyIncome
{
	int64_t pastures = 0;
	int64_t fishery = 0;
};

/// Active regional services require the governor within this town's saved claim.
DLL_LINKAGE TerrainDailyIncome terrainDailyIncome(const CGTownInstance & town);
DLL_LINKAGE int64_t terrainDailyGold(const CGTownInstance & town);
DLL_LINKAGE ResourceSet applyQuarryConstructionDiscount(const CGTownInstance & town, ResourceSet cost);
/// Normal mana only. Consumers must apply this after personal overflow recovery.
DLL_LINKAGE int cisternManaRecovery(const CGHeroInstance & hero);
DLL_LINKAGE bool terrainProvisioningEnabled(const IGameInfoCallback & callback);
DLL_LINKAGE int effectiveTerrainProjectStep(const CGTownInstance & town, ProjectType type, int completedRank);
DLL_LINKAGE int cisternBufferCapacity(const CGTownInstance & town, int completedRank);
DLL_LINKAGE int cisternBufferCapacity(const CGHeroInstance & hero);
}
