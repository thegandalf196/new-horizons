/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectService.h"
#include "GovernorFactionProjectService.h"
#include "GovernorExpansionService.h"
#include "CGameHandler.h"
#include "CartStoresTransactions.h"
#include "../lib/CPlayerState.h"
#include "../lib/GameLibrary.h"
#include "../lib/entities/hero/CHeroHandler.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/EstatesStewardship.h"
#include "../lib/mapObjects/GovernorProjects.h"
#include "../lib/mapObjects/GovernorResearch.h"
#include "../lib/mapping/CMap.h"
#include "../lib/networkPacks/GovernorProjectPacks.h"

namespace newHorizonsGovernors
{
std::vector<ServiceSnapshot> snapshotGovernorDawn(CGameHandler & handler)
{
	std::vector<ServiceSnapshot> result;
	const int currentDay = handler.gameInfo().getCalendar().getCurrentDay();
	if(!projectsEnabled(handler.gameInfo()) || currentDay == 0)
		return result;
	const auto & map = handler.gameState().getMap();
	std::vector<const CGTownInstance *> towns;
	for(const auto & [owner, kingdom] : handler.gameState().players)
	{
		const auto ownedTowns = kingdom.getTowns();
		towns.insert(towns.end(), ownedTowns.begin(), ownedTowns.end());
	}
	std::ranges::sort(towns, {}, &CGTownInstance::id);
	for(const auto * town : towns)
	{
		const bool serving = isServing(*town);
		const auto & project = map.governorProject(town->id);
		if(!serving && (project.empty() || !canWorkOnProject(*town)))
			continue;
		const auto * governor = newHorizonsEstates::townSteward(*town);
		ServiceSnapshot snapshot;
		snapshot.town = town->id;
		snapshot.hero = governor->id;
		snapshot.owner = town->getOwner();
		snapshot.day = currentDay + 1;
		snapshot.project = project;
		if(!snapshot.project.empty() && canWorkOnProject(*town))
			snapshot.work = workPerDawn(*town, snapshot.project.type, snapshot.project.spell);
		snapshot.experience = serving ? serviceExperience(*town, *governor) : 0;
		result.push_back(std::move(snapshot));
	}
	return result;
}

void settleGovernorDawn(CGameHandler & handler, const std::vector<ServiceSnapshot> & snapshots)
{
	for(const auto & snapshot : snapshots)
	{
		const auto * town = handler.gameInfo().getTown(snapshot.town);
		const auto * hero = handler.gameInfo().getHero(snapshot.hero);
		const auto & map = handler.gameState().getMap();
		if(!town || !hero || town->getOwner() != snapshot.owner || hero->getOwner() != snapshot.owner
			|| handler.gameInfo().getCalendar().getCurrentDay() != snapshot.day
			|| map.governorLastServiceDay(snapshot.town) >= snapshot.day
			|| map.governorProject(snapshot.town) != snapshot.project
			|| (snapshot.project.empty() ? !isServing(*town) : !canWorkOnProject(*town))
			|| newHorizonsEstates::townSteward(*town) != hero)
			continue;
		cartStoresTransactions::refillFromFoundry(handler, *town);
		drillResidentsAtDawn(handler, *town);
		GovernorProjectChanged update;
		update.town = snapshot.town;
		update.owner = snapshot.owner;
		update.before = update.after = snapshot.project;
		update.serviceDayBefore = map.governorLastServiceDay(snapshot.town);
		update.serviceDayAfter = snapshot.day;
		if(!snapshot.project.empty())
		{
			const bool eligible = canAdvanceProject(*town, snapshot.project);
			const bool paused = eligible && mineGuardProjectPaused(*town, snapshot.project);
			update.workAward = eligible && !paused ? snapshot.work : 0;
			const int64_t remaining = snapshot.project.requiredWork - snapshot.project.completedWork;
			const bool alreadyTaught = spellProjectType(snapshot.project.type)
				&& canCompleteResearch(*town, snapshot.project.spell) && !eligibleResearchSpell(*town, snapshot.project.spell);
			update.completed = eligible && !paused && (update.workAward >= remaining || alreadyTaught);
			if(!eligible || update.completed)
				update.after = {};
			else
				update.after.completedWork += std::min(update.workAward, remaining);
		}
		handler.sendAndApply(update);
		if(update.completed)
			logGlobal->info("Governor project completed day=%d player=%d type=%d town=%d target=%d",
				snapshot.day, snapshot.owner.getNum(), static_cast<int>(snapshot.project.type), snapshot.town.getNum(), snapshot.project.target.getNum());
		if(update.completed)
			completeFactionProject(handler, *town, snapshot.project);
		if(update.completed && spellProjectType(snapshot.project.type))
		{
			if(const auto * resident = town->getVisitingHero())
				handler.giveGovernorResearchSpells(town, resident);
			if(const auto * resident = town->getGarrisonHero())
				handler.giveGovernorResearchSpells(town, resident);
		}
		const auto levelLimit = map.levelLimit;
		const auto maximum = LIBRARY->heroh->reqExp(levelLimit != 0 ? levelLimit : LIBRARY->heroh->maxSupportedLevel());
		if(hero->exp < maximum && snapshot.experience > 0 && isServing(*town))
			handler.giveExperienceWithoutLevelUp(hero, std::min<TExpType>(snapshot.experience, maximum - hero->exp));
	}
}
}
