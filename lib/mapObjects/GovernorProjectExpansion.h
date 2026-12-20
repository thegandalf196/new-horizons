/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"

#include <vector>

struct Bonus;
class IGameInfoCallback;
class JsonNode;

/// Seven provisional projects and the growth Fishery, captured by towns.governorRules.projectExpansionVersion.
/// Released saves have no marker: they keep the Gold Fishery and offer none of these projects.
namespace newHorizonsGovernors
{
DLL_LINKAGE bool projectExpansionEnabled(const IGameInfoCallback & callback);
/// projectExpansionVersion 2 adds the faction programs and retires the caravan-era projects.
DLL_LINKAGE bool factionProgramsEnabled(const IGameInfoCallback & callback);
/// Ranked expansion tracks; Scriptorium is a per-spell order instead.
DLL_LINKAGE bool expansionTrackType(ProjectType type);
DLL_LINKAGE int expansionMaximumRank(const IGameInfoCallback & callback, ProjectType type);
/// Captured-rule form for save validation, independent of the match option.
DLL_LINKAGE int expansionMaximumRank(const JsonNode & rules, ProjectType type);
DLL_LINKAGE std::optional<ProjectQuote> expansionProjectQuote(const CGTownInstance & town, ProjectType type, SpellID spell);
/// Completed rank while the governor can work in this district, otherwise zero.
DLL_LINKAGE int activeExpansionRank(const CGTownInstance & town, ProjectType type);

/// Public Works orders, Armory drills, Ossuary hit points and War Seminars per calendar week.
DLL_LINKAGE bool weeklyAllowanceType(ProjectType type);
DLL_LINKAGE int weeklyAllowanceCapacity(const IGameInfoCallback & callback, ProjectType type, int completedRank);
DLL_LINKAGE int weeklyAllowanceCapacity(const JsonNode & rules, ProjectType type, int completedRank);
DLL_LINKAGE int weeklyAllowanceRemaining(const CGTownInstance & town, ProjectType type);

/// Economic.
DLL_LINKAGE int64_t taxReformDailyGold(const CGTownInstance & town);
/// Ordinary building orders today, including an unused weekly Public Works order.
DLL_LINKAGE int dailyBuildingOrderCap(const CGTownInstance & town);
/// True when the next ordinary order would spend this week's Public Works order.
DLL_LINKAGE bool nextBuildingUsesPublicWorks(const CGTownInstance & town);
DLL_LINKAGE int commodityExchangeMarkets(const CGTownInstance & town);

/// Terrain.
DLL_LINKAGE int woodlandTiles(const CGTownInstance & town);
DLL_LINKAGE int forestryWoodDiscount(const CGTownInstance & town, int completedRank);
DLL_LINKAGE ResourceSet applyForestryConstructionDiscount(const CGTownInstance & town, ResourceSet cost);
DLL_LINKAGE int fisheryGrowthStep(const CGTownInstance & town, int completedRank);
/// Weekly growth added to a core creature line of this town by the revised Fishery.
DLL_LINKAGE int fisheryCreatureGrowth(const CGTownInstance & town, CreatureID creature);
std::optional<ProjectQuote> fisheryGrowthQuote(const CGTownInstance & town);

/// Military, Magic and Faction.
DLL_LINKAGE bool hasArmoryDrill(const CGHeroInstance & hero);
DLL_LINKAGE bool canDrillHero(const CGTownInstance & town, const CGHeroInstance & hero);
DLL_LINKAGE std::vector<Bonus> armoryDrillBonuses(const CGTownInstance & town);
DLL_LINKAGE bool scriptoriumSource(const CGTownInstance & town, SpellID spell);
DLL_LINKAGE std::vector<SpellID> scriptoriumCandidates(const CGTownInstance & town);
DLL_LINKAGE int64_t ossuaryRitesRemaining(const CGTownInstance & town);
}

namespace newHorizonsGovernors::detail
{
struct ExpansionQuoteRow
{
	int gold;
	int wood;
	int ore;
	int baseWork;
	int workPerRank;
	int maximumRank;
};

ExpansionQuoteRow expansionQuoteRow(const IGameInfoCallback & callback, ProjectType type);
/// The next rank's cost and work, or nothing at the maximum rank.
std::optional<ProjectQuote> expansionRankQuote(const CGTownInstance & town, ProjectType type);
std::optional<ProjectQuote> economicProjectQuote(const CGTownInstance & town, ProjectType type);
std::optional<ProjectQuote> forestryProjectQuote(const CGTownInstance & town);
std::optional<ProjectQuote> serviceProjectQuote(const CGTownInstance & town, ProjectType type);
std::optional<ProjectQuote> scriptoriumQuote(const CGTownInstance & town, SpellID spell);
std::optional<ProjectQuote> factionProgramQuote(const CGTownInstance & town, ProjectType type);
}
