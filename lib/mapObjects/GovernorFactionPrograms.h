/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"

class IGameInfoCallback;

/// Eleven provisional faction programs, captured by towns.governorRules.projectExpansionVersion 2.
/// The same captured version retires the caravan-era projects and Stormclouds and Deep Portal from new
/// matches; older saves keep every project they captured.
namespace newHorizonsGovernors
{
DLL_LINKAGE bool factionProgramType(ProjectType type);
/// True when this match no longer offers the project. Completed ranks of older saves keep their effects.
DLL_LINKAGE bool retiredProjectType(const IGameInfoCallback & callback, ProjectType type);
DLL_LINKAGE bool factionProgramBuildingPresent(const CGTownInstance & town, ProjectType type);
/// Completed rank while the building stands and the governor can work in this district, otherwise zero.
DLL_LINKAGE int activeFactionProgramRank(const CGTownInstance & town, ProjectType type);

/// Castle. Stables Movement and Post Horses share one stacking key, so a hero keeps only the larger bonus.
DLL_LINKAGE const std::string & stablesMovementStacking();
DLL_LINKAGE int postHorsesPercent(const CGTownInstance & town);
DLL_LINKAGE int royalStablesMorale(const CGTownInstance & town);
/// Rampart: combats after the first that keep the Fountain's blessing, and the blessing's Luck.
DLL_LINKAGE int pilgrimageExtraCombats(const CGTownInstance & town);
DLL_LINKAGE int pilgrimageLuck(const CGTownInstance & town, int ordinary);
/// Inferno.
DLL_LINKAGE int fireAdeptsSpellPower(const CGTownInstance & town);
DLL_LINKAGE int infernalPactLuck(const CGTownInstance & town);
/// Necropolis: the best attuned Amplifier among the player's towns; Amplifiers do not stack.
DLL_LINKAGE int amplifierAttunementPoints(const IGameInfoCallback & callback, PlayerColor player);
/// Dungeon.
DLL_LINKAGE int portalAttunementPercent(const CGTownInstance & town);
/// Movement a hero keeps after jumping from this town's Portal of Summoning.
DLL_LINKAGE int portalKeptMovement(const CGTownInstance & source, int remaining);
DLL_LINKAGE int portalKeptMovement(const CGHeroInstance & hero);
DLL_LINKAGE int warSeminarPercent(const CGTownInstance & town);
/// Stronghold, Fortress and Conflux.
DLL_LINKAGE int ballistaCrewSiege(const CGTownInstance & town);
DLL_LINKAGE int bloodRitesPercent(const CGTownInstance & town);
DLL_LINKAGE int phoenixRookeryGrowth(const CGTownInstance & town, CreatureID creature);
}
