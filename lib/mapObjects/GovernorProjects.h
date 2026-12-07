/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjectState.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

class CGHeroInstance;
class CGTownInstance;
class CGMine;
class CGDwelling;
class IGameInfoCallback;

namespace newHorizonsGovernors
{
struct ProjectQuote
{
	ResourceSet cost;
	int64_t requiredWork = 0;
	int32_t targetLevel = 0;
	ResourceSet dailyIncomeIncrease;
	std::vector<std::pair<CreatureID, int>> weeklyGrowthIncrease;
	int fortificationHpIncrease = 0;
	int jurisdictionRadiusIncrease = 0;
	int mineGuardsIncrease = 0;
	int eligibleTiles = 0;
	int nextCapacity = 0;
	int manaRecoveryIncrease = 0;
	int constructionOreDiscountIncrease = 0;
	int constructionWoodDiscountIncrease = 0;
	int cartStoresPerWeekIncrease = 0;
	std::string effectDescription;
	std::vector<ProjectFocus> focusChoices;
};

struct WorkRate
{
	int64_t base = 0;
	int64_t skill = 0;
	int64_t attributes = 0;
	int64_t perks = 0;
	int64_t total = 0;
};

DLL_LINKAGE bool projectsEnabled(const IGameInfoCallback & callback);
DLL_LINKAGE bool projectTracksEnabled(const IGameInfoCallback & callback);
/// Existing holding levels count upgrades above baseline I; independent tracks start at zero.
DLL_LINKAGE int currentLevel(const CGTownInstance & town, ProjectType type,
	ObjectInstanceID target = ObjectInstanceID::NONE);
DLL_LINKAGE int maximumLevel(const CGTownInstance & town, ProjectType type);
/// Work uses the appointed town's persistent claim, independently of town-resident services.
DLL_LINKAGE bool canWorkOnProject(const CGTownInstance & town);
/// All work amounts use WORK_SCALE hundredths, including the returned daily rate.
DLL_LINKAGE std::optional<ProjectQuote> projectQuote(const CGTownInstance & town, ProjectType type,
	ObjectInstanceID target, SpellID spell = SpellID::NONE, const std::vector<int3> & targetTiles = {}, ProjectFocus focus = ProjectFocus::NONE);
DLL_LINKAGE bool canAdvanceProject(const CGTownInstance & town, const ProjectState & project);
/// A paid guard project waits without losing work if authored armies fill every available slot.
DLL_LINKAGE bool mineGuardProjectPaused(const CGTownInstance & town, const ProjectState & project);
DLL_LINKAGE WorkRate workRate(const CGHeroInstance & hero, ProjectType type, SpellID spell = SpellID::NONE);
DLL_LINKAGE int64_t workPerDawn(const CGTownInstance & town, ProjectType type, SpellID spell = SpellID::NONE);
DLL_LINKAGE int64_t serviceExperience(const CGTownInstance & town, const CGHeroInstance & hero);
DLL_LINKAGE int mineProductionBonus(const CGMine & mine);
/// Project an owned mine with additional pre-handicap output.
DLL_LINKAGE ResourceSet mineIncomeWithAdditionalOutput(const CGMine & mine, int64_t extraBaseOutput);
DLL_LINKAGE int dwellingGrowthBonus(const CGDwelling & dwelling, size_t row);
DLL_LINKAGE int fortificationHitPointsBonus(const CGTownInstance & town);
}
