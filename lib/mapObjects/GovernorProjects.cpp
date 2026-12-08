/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjects.h"
#include "GovernorProjectBalance.h"
#include "GovernorProjectQuotes.h"
#include "GovernorProjectRanks.h"
#include "GovernorTerrainEconomy.h"
#include "GovernorFactionProjects.h"
#include "GovernorFactionPrograms.h"
#include "GovernorProjectExpansion.h"
#include "GovernorLandUse.h"
#include "GovernorFactionFocus.h"
#include "../caravan/GovernorCaravanProjects.h"
#include "GovernorResearch.h"
#include "EstatesStewardship.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "CGDwelling.h"
#include "MiscObjects.h"
#include "../CCreatureHandler.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"

#include <limits>

namespace newHorizonsGovernors
{
bool canWorkOnProject(const CGTownInstance & town)
{
	if(!projectsEnabled(*town.cb) || !town.getOwner().isValidPlayer())
		return false;
	const auto * governor = newHorizonsEstates::townSteward(town);
	if(!governor || governor->getOwner() != town.getOwner())
		return false;
	if(isServing(town))
		return true;
	return town.cb->gameState().getMap().governorJurisdictionTown(governor->visitablePos()) == town.id;
}


std::optional<ProjectQuote> projectQuote(const CGTownInstance & town, ProjectType type, ObjectInstanceID targetId, SpellID spell, const std::vector<int3> & targetTiles, ProjectFocus focus)
{
	if(!projectsEnabled(*town.cb) || !town.getOwner().isValidPlayer()
		|| (!spellProjectType(type) && spell != SpellID::NONE) || retiredProjectType(*town.cb, type))
		return std::nullopt;

	if(!targetTiles.empty() && type != ProjectType::SALT_THE_EARTH && type != ProjectType::LAND_RECLAMATION)
		return std::nullopt;
	if(focus != ProjectFocus::NONE && type != ProjectType::MYSTIC_POND && type != ProjectType::LIBRARY_OBSERVATORY
		&& type != ProjectType::CHANGE_POND_FOCUS && type != ProjectType::CHANGE_LIBRARY_FOCUS)
		return std::nullopt;
	if(type == ProjectType::RESEARCH_PROGRAM || type == ProjectType::GUARD_PROGRAM)
		return programProjectQuote(town, type, targetId);
	if(landProjectType(type))
		return targetId == town.id ? landProjectQuote(town, type, targetTiles) : std::nullopt;
	if(type == ProjectType::FOUNDRY)
		return std::nullopt; // Retired with Ammo Cart Stores: never offered; existing ranks are inert.
	if(requiresProjectExpansionFormat(type))
		return targetId == town.id ? expansionProjectQuote(town, type, spell) : std::nullopt;
	if(type == ProjectType::FISHERY && projectExpansionEnabled(*town.cb))
		return targetId == town.id ? fisheryGrowthQuote(town) : std::nullopt;
	if(terrainProjectType(type))
		return targetId == town.id ? terrainProjectQuote(town, type) : std::nullopt;
	if(factionProjectType(type) || type == ProjectType::CHANGE_POND_FOCUS || type == ProjectType::CHANGE_LIBRARY_FOCUS)
		return targetId == town.id ? factionProjectQuote(town, type, focus) : std::nullopt;
	if(caravanProjectType(type))
		return targetId == town.id ? caravanProjectQuote(town, type) : std::nullopt;
	if(type == ProjectType::JURISDICTION || type == ProjectType::FORTIFICATIONS || type == ProjectType::SPELL_RESEARCH)
		return targetId == town.id ? detail::townProjectQuote(town, type, spell) : std::nullopt;
	const auto * target = town.cb->getObj(targetId, false);
	if(!target || target->getOwner() != town.getOwner()
		|| town.cb->gameState().getMap().governorJurisdictionTown(target->visitablePos()) != town.id)
		return std::nullopt;
	if(type == ProjectType::MINE_GUARDS)
	{
		const auto * mine = dynamic_cast<const CGMine *>(target);
		if(!mine || !mine->canReceiveGovernorGuards() || mine->companyDefenderCount() >= guardProgramCapacity(town, targetId))
			return std::nullopt;
		ProjectQuote quote;
		quote.targetLevel = 5;
		quote.mineGuardsIncrease = guardProgramCapacity(town, targetId) - mine->companyDefenderCount();
		quote.nextCapacity = guardProgramCapacity(town, targetId);
		quote.requiredWork = 400 * WORK_SCALE;
		quote.cost[GameResID::GOLD] = 1000;
		return quote;
	}
	const int level = town.cb->getGovernorDevelopmentLevel(targetId) + 1;
	if(level < 1 || level > maximumLevel(town, type))
		return std::nullopt;
	if(type == ProjectType::MINE)
		if(const auto * mine = dynamic_cast<const CGMine *>(target))
			return detail::mineProjectQuote(town, *mine, level);
	if(type == ProjectType::DWELLING)
		if(const auto * dwelling = dynamic_cast<const CGDwelling *>(target))
			return detail::dwellingProjectQuote(town, *dwelling, level);
	return std::nullopt;
}

bool canAdvanceProject(const CGTownInstance & town, const ProjectState & project)
{
	if(project.empty() || project.owner != town.getOwner())
		return false;
	if(project.type == ProjectType::MINE_GUARDS)
	{
		const auto * mine = dynamic_cast<const CGMine *>(town.cb->getObj(project.target, false));
		return mine && !mine->isAbandoned() && project.targetLevel == 5 && mine->getOwner() == town.getOwner()
			&& town.cb->gameState().getMap().governorJurisdictionTown(mine->visitablePos()) == town.id;
	}
	if(spellProjectType(project.type))
		return project.target == town.id && canCompleteResearch(town, project.spell);
	if(landProjectType(project.type))
		return canAdvanceLandProject(town, project);
	const auto quote = projectQuote(town, project.type, project.target, project.spell, project.targetTiles, project.focus);
	return quote && quote->targetLevel == project.targetLevel;
}

bool mineGuardProjectPaused(const CGTownInstance & town, const ProjectState & project)
{
	if(project.type != ProjectType::MINE_GUARDS && project.type != ProjectType::GUARD_PROGRAM)
		return false;
	const auto * mine = dynamic_cast<const CGMine *>(town.cb->getObj(project.target, false));
	return mine && mine->companyDefenderCount() < guardProgramCapacity(town, project.target) && !mine->canReceiveGovernorGuards();
}

int mineProductionBonus(const CGMine & mine)
{
	if(!projectsEnabled(*mine.cb) || mine.producedResource.getNum() < 0 || mine.producedResource.getNum() > 6)
		return 0;
	const int level = mine.cb->getGovernorDevelopmentLevel(mine.id);
	return level * detail::balanceAt(*mine.cb, "mineOutputPerGrade", mine.producedResource.getNum(),
		mine.producedResource == GameResID::GOLD ? 250 : 1);
}

int dwellingGrowthBonus(const CGDwelling & dwelling, size_t row)
{
	const auto category = detail::supportedDwellingCategory(dwelling, row);
	if(!projectsEnabled(*dwelling.cb) || !category)
		return 0;
	const bool core = *category == newHorizonsCreatures::CreatureCategory::CORE;
	return dwelling.cb->getGovernorDevelopmentLevel(dwelling.id)
		* detail::balance(*dwelling.cb, core ? "dwellingCoreGrowthPerGrade" : "dwellingEliteGrowthPerGrade", core ? 2 : 1);
}

int fortificationHitPointsBonus(const CGTownInstance & town)
{
	return projectsEnabled(*town.cb) && town.hasFort() ? town.cb->getGovernorDevelopmentLevel(town.id)
		* detail::balance(*town.cb, "fortHpPerGrade", 50) : 0;
}
}
