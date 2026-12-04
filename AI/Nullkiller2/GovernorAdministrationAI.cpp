/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorAdministrationAI.h"
#include "Engine/Nullkiller.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorProjects.h"

namespace NK2AI
{
namespace
{
bool hasImminentTownThreat(const Nullkiller & ai, const CGTownInstance & town)
{
	if(!ai.dangerHitMap->isHitMapUpToDate())
		return true;
	const auto imminent = [](const HitMapInfo & threat)
	{
		return threat.danger != 0 && threat.turn <= 1;
	};
	const auto & forecast = ai.dangerHitMap->getObjectThreat(&town);
	return imminent(forecast.fastestDanger) || imminent(forecast.maximumDanger)
		|| std::ranges::any_of(ai.dangerHitMap->getTownThreats(&town), imminent);
}

bool canRetainGovernor(const Nullkiller & ai, const CGTownInstance & town, const CGHeroInstance & hero)
{
	return newHorizonsGovernors::isServing(town)
		&& ai.heroManager->getHeroRoleOrDefaultInefficient(&hero) == HeroRole::SCOUT
		&& !hasImminentTownThreat(ai, town);
}

int appointmentPreference(const CGHeroInstance & hero, const CGTownInstance & town)
{
	if(newHorizonsHeroes::benefitsFromStewardship(hero, town))
		return 2;
	return hero.hasActivePerk("new-horizons:estates", "new-horizons:estates.stewardship") ? 1 : 0;
}
}

bool governorAdministrationEnabled(const IGameInfoCallback & callback)
{
	if(!newHorizonsGovernors::enabled(callback) && !newHorizonsGovernors::projectsEnabled(callback))
		return false;
	const auto & policy = callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["aiAdministration"];
	return policy.isNull() || policy.Bool();
}

void appointResidentGovernors(Nullkiller & ai)
{
	if(!governorAdministrationEnabled(*ai.cc))
		return;
	auto towns = ai.cc->getTownsInfo();
	std::ranges::sort(towns, {}, &CGTownInstance::id);
	for(const auto * town : towns)
	{
		if(newHorizonsEstates::townSteward(*town) || hasImminentTownThreat(ai, *town))
			continue;
		const CGHeroInstance * best = nullptr;
		for(const auto * hero : {town->getVisitingHero(), town->getGarrisonHero()})
		{
			if(!hero || ai.heroManager->getHeroRoleOrDefaultInefficient(hero) != HeroRole::SCOUT
				|| !newHorizonsGovernors::canAppoint(*town, *hero)
				|| newHorizonsEstates::stewardedTown(*hero))
				continue;
			if(!best || appointmentPreference(*hero, *town) > appointmentPreference(*best, *town)
				|| (appointmentPreference(*hero, *town) == appointmentPreference(*best, *town) && hero->id < best->id))
				best = hero;
		}
		if(best)
			ai.cc->assignTownSteward(town->id, best->id);
	}
}

void reserveResidentGovernors(Nullkiller & ai)
{
	if(!governorAdministrationEnabled(*ai.cc))
		return;
	for(const auto * hero : ai.cc->getHeroesInfo())
	{
		const auto reason = ai.getHeroLockedReason(hero);
		const auto * town = newHorizonsEstates::stewardedTown(*hero);
		const bool retain = town && canRetainGovernor(ai, *town, *hero);
		if(reason == HeroLockedReason::GOVERNOR && !retain)
			ai.unlockHero(hero);
		else if(reason == HeroLockedReason::NOT_LOCKED && retain)
			ai.lockHero(hero, HeroLockedReason::GOVERNOR);
	}
}
}
