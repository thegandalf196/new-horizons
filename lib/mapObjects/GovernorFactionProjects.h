/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"
#include "GovernorProjectFocus.h"

class IObjectInterface;

namespace newHorizonsGovernors
{
DLL_LINKAGE bool factionProjectType(ProjectType type);
DLL_LINKAGE bool factionProjectBuildingPresent(const CGTownInstance & town, ProjectType type);
DLL_LINKAGE std::optional<ProjectQuote> factionProjectQuote(const CGTownInstance & town, ProjectType type,
	ProjectFocus focus = ProjectFocus::NONE);
DLL_LINKAGE int factionResearchWorkBonusPercent(const CGTownInstance & town, SpellID spell = SpellID::NONE);
DLL_LINKAGE int factionMysticPondPicks(const CGTownInstance & town);
DLL_LINKAGE int factionPortalWeeklyChoices(const CGTownInstance & town);
DLL_LINKAGE bool canSelectFactionPortalSource(const CGTownInstance & town, int week);
DLL_LINKAGE int factionReservoirBuffer(const CGTownInstance & town);
DLL_LINKAGE int factionBufferReward(const IObjectInterface * object, int ordinary);
DLL_LINKAGE int factionBrimstoneSpellPowerBonus(const CGTownInstance & town);
DLL_LINKAGE int factionBrimstoneDailySulfurBonus(const CGTownInstance & town);
DLL_LINKAGE int factionCreatureGrowthBonus(const CGTownInstance & town, CreatureID creature);
}
