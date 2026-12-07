/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../CPlayerState.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapObjects/EstatesStewardship.h"
#include "../mapObjects/GovernorProjects.h"
#include "../mapObjects/GovernorProjectBalance.h"
#include "../mapObjects/GovernorResearch.h"
#include "../mapObjects/GovernorProjectRanks.h"
#include "../mapObjects/GovernorLandUse.h"
#include "../mapObjects/GovernorFoundry.h"
#include "../mapObjects/GovernorProjectExpansion.h"
#include "../mapping/CMap.h"

namespace
{
using namespace newHorizonsGovernors;

void validateCommission(const CGTownInstance & town, const GovernorProjectChanged & pack)
{
	const auto & next = pack.after;
	if(!pack.before.empty() || next.empty() || pack.completed || next.owner != pack.owner
		|| next.completedWork != 0 || pack.workAward != 0 || !newHorizonsEstates::townSteward(town))
		throw std::runtime_error("Invalid Governor commission");

	const auto quote = projectQuote(town, next.type, next.target, next.spell, next.targetTiles, next.focus);
	if(!quote || quote->cost != pack.cost || quote->cost != next.paidCost
		|| quote->requiredWork != next.requiredWork || quote->targetLevel != next.targetLevel)
		throw std::runtime_error("Governor commission does not match its current quote");
}

void validateService(const CGTownInstance & town, const GovernorProjectChanged & pack, int day)
{
	if(!pack.cost.empty() || pack.serviceDayAfter != day || pack.serviceDayAfter <= pack.serviceDayBefore)
		throw std::runtime_error("Invalid Governor service evaluation");

	if(pack.before.empty())
	{
		if(!isServing(town) || !pack.after.empty() || pack.completed || pack.workAward != 0)
			throw std::runtime_error("Cannot advance an idle Governor project");
		return;
	}
	if(!canWorkOnProject(town))
		throw std::runtime_error("Governor project work requires its town's jurisdiction");

	const bool eligible = canAdvanceProject(town, pack.before);
	const int64_t maximumAward = static_cast<int64_t>(detail::balance(*town.cb, "baseWork", 100))
		* detail::balance(*town.cb, "rateCapPercent", 200);
	if(pack.workAward < 0 || pack.workAward > maximumAward)
		throw std::runtime_error("Invalid Governor work award");
	if(!eligible)
	{
		if(!pack.after.empty() || pack.completed || pack.workAward != 0)
			throw std::runtime_error("Invalid cancellation for an ineligible Governor project");
		return;
	}

	if(mineGuardProjectPaused(town, pack.before))
	{
		if(pack.after != pack.before || pack.completed || pack.workAward != 0)
			throw std::runtime_error("A blocked Governor guard project must retain its paid work");
		return;
	}

	const auto remaining = pack.before.requiredWork - pack.before.completedWork;
	const bool taughtElsewhere = spellProjectType(pack.before.type)
		&& !eligibleResearchSpell(town, pack.before.spell);
	if(pack.workAward >= remaining || taughtElsewhere)
	{
		if(!pack.after.empty() || !pack.completed)
			throw std::runtime_error("Invalid Governor project completion");
		return;
	}

	auto expected = pack.before;
	expected.completedWork += pack.workAward;
	if(pack.completed || pack.after != expected || pack.workAward == 0)
		throw std::runtime_error("Invalid Governor project progress");
}

void applyCompletion(CMap & map, CGTownInstance & town, const ProjectState & project)
{
	if(landProjectType(project.type))
	{
		applyLandProject(map, town, project);
		return;
	}
	if(independentProjectTrack(project.type))
	{
		map.storeGovernorProjectRank(project.type, project.target, project.targetLevel);
		if(project.type == ProjectType::GUARD_PROGRAM)
		{
			auto * mine = dynamic_cast<CGMine *>(map.getObject(project.target));
			if(!mine) throw std::runtime_error("Missing Governor guard target");
			mine->replenishGovernorGuards(guardProgramCapacity(town, project.target));
		}
		if(project.type == ProjectType::MYSTIC_POND || project.type == ProjectType::LIBRARY_OBSERVATORY)
			map.storeGovernorProjectFocus(project.type, project.target, project.focus);
		return;
	}
	if(project.type == ProjectType::CHANGE_POND_FOCUS || project.type == ProjectType::CHANGE_LIBRARY_FOCUS)
	{
		map.storeGovernorProjectFocus(project.type == ProjectType::CHANGE_POND_FOCUS ? ProjectType::MYSTIC_POND
			: ProjectType::LIBRARY_OBSERVATORY, project.target, project.focus);
		return;
	}
	switch(project.type)
	{
		case ProjectType::JURISDICTION:
			if(!map.expandGovernorJurisdiction(town.id))
				throw std::runtime_error("Invalid Governor jurisdiction expansion");
			return;
		case ProjectType::SPELL_RESEARCH:
		case ProjectType::SCRIPTORIUM:
			town.governorResearch.completed.insert(project.spell);
			return;
		case ProjectType::MINE_GUARDS:
		{
			auto * mine = dynamic_cast<CGMine *>(map.getObject(project.target));
			if(!mine || project.targetLevel != 5)
				throw std::runtime_error("Invalid Governor mine guard target");
			mine->replenishGovernorGuards(guardProgramCapacity(town, project.target));
			return;
		}
		case ProjectType::MINE:
		case ProjectType::DWELLING:
		case ProjectType::FORTIFICATIONS:
			if(project.targetLevel != map.governorDevelopmentLevel(project.target) + 1)
				throw std::runtime_error("Invalid Governor development grade");
			map.storeGovernorDevelopment(project.target, project.targetLevel);
			return;
		default:
			throw std::runtime_error("Missing completed Governor project");
	}
}
}

void GameStatePackVisitor::visitGovernorProjectChanged(GovernorProjectChanged & pack)
{
	pack.before.validate();
	pack.after.validate();
	auto * town = gs.getTown(pack.town);
	if(!town || !pack.owner.isValidPlayer() || town->getOwner() != pack.owner
		|| !gs.players.contains(pack.owner) || !projectsEnabled(*town->cb))
		throw std::runtime_error("Governor project update requires an owned enabled town");
	auto & map = gs.getMap();
	if(map.governorProject(pack.town) != pack.before || map.governorLastServiceDay(pack.town) != pack.serviceDayBefore)
		throw std::runtime_error("Stale Governor project update");

	auto & resources = gs.players.at(pack.owner).resources;
	if(!resources.canAfford(pack.cost))
		throw std::runtime_error("Unaffordable Governor project");
	const bool serving = pack.serviceDayBefore != pack.serviceDayAfter;
	if(serving)
		validateService(*town, pack, gs.getCalendar().getCurrentDay());
	else
		validateCommission(*town, pack);

	if(pack.completed)
		applyCompletion(map, *town, pack.before);
	map.storeGovernorProject(pack.town, pack.after);
	if(serving)
		map.storeGovernorServiceDay(pack.town, pack.serviceDayAfter);
	resources -= pack.cost;
}

void GameStatePackVisitor::visitGovernorAllowanceSpent(GovernorAllowanceSpent & pack)
{
	const auto * town = gs.getTown(pack.town);
	if(!town || !town->getOwner().isValidPlayer() || !projectExpansionEnabled(*town->cb)
		|| !weeklyAllowanceType(pack.type) || pack.week != foundryWeek(gs.getCalendar()))
		throw std::runtime_error("Governor allowance use requires an owned town in the current week");
	gs.getMap().spendGovernorWeeklyAllowance(pack.type, pack.town, pack.week, pack.amount);
}
