/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StewardReminder.h"
#include "GovernorReminderPaths.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorAppointments.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/texts/MetaString.h"

#include <algorithm>

namespace stewardReminder
{
namespace
{
std::string vacancyText(const CGTownInstance & town, const CGHeroInstance & hero, const char * textId)
{
	MetaString text = MetaString::createFromTextID(textId);
	text.replaceTextID(town.getNameTextID());
	text.replaceTextID(hero.getNameTextID());
	return text.toString(&GAME->translator());
}

std::optional<std::string> governorVacancyReminder(const std::vector<const CGTownInstance *> & towns,
	const std::vector<const CGHeroInstance *> & heroes)
{
	const CGTownInstance * vacantTown = nullptr;
	const CGHeroInstance * availableHero = nullptr;
	for(const auto * town : towns)
	{
		const auto day = static_cast<uint32_t>(town->cb->getCalendar().getCurrentDay());
		if(newHorizonsEstates::townSteward(*town) || newHorizonsGovernors::townAppointmentReadyDay(*town) > day)
			continue;
		const auto available = [town, day](const auto * hero)
		{
			return hero->getOwner() == town->getOwner() && newHorizonsEstates::eligibleSteward(hero)
				&& !newHorizonsEstates::stewardedTown(*hero)
				&& newHorizonsGovernors::heroAppointmentReadyDay(*hero) <= day;
		};
		const auto resident = std::ranges::find_if(heroes, [town, &available](const auto * hero)
		{
			return available(hero) && newHorizonsGovernors::canAppoint(*town, *hero);
		});
		if(resident != heroes.end())
			return vacancyText(*town, **resident, "new-horizons.governors.reminder.vacant");
		const auto candidate = std::ranges::find_if(heroes, available);
		if(!vacantTown && candidate != heroes.end())
		{
			vacantTown = town;
			availableHero = *candidate;
		}
	}
	if(vacantTown)
		return vacancyText(*vacantTown, *availableHero, "new-horizons.governors.reminder.vacantOffsite");
	return std::nullopt;
}

std::optional<std::string> projectGovernorReminder(const std::vector<const CGTownInstance *> & towns)
{
	const CGTownInstance * away = nullptr;
	for(const auto * town : towns)
	{
		const auto * governor = newHorizonsEstates::townSteward(*town);
		if(!governor || newHorizonsGovernors::isServing(*town))
			continue;
		if(newHorizonsGovernors::projectTracksEnabled(*town->cb))
		{
			if(governor->movementPointsRemaining() <= 0)
				continue;
			const auto paths = GAME->interface()->getPathsInfo(governor);
			const auto reachable = [&paths](const int3 & tile)
			{
				return canEnterToday(*paths, tile);
			};
			if(!reachable(town->visitablePos())
				&& !std::ranges::any_of(GAME->interface()->cb->getGovernorJurisdictionTiles(town->id), reachable))
				continue;
		}
		away = town;
		if(!town->cb->getGovernorProject(town->id).empty() && !newHorizonsGovernors::canWorkOnProject(*town))
			break;
	}
	if(!away)
		return std::nullopt;
	const auto * governor = newHorizonsEstates::townSteward(*away);
	const auto governorName = GAME->translator().translate(governor->getNameTextID());
	const auto townName = GAME->translator().translate(away->getNameTextID());
	if(newHorizonsGovernors::projectTracksEnabled(*away->cb))
		return governorName + " is outside the jurisdiction of " + townName
			+ ". Project work, administrative XP and governor benefits pause at dawn. End the turn anyway?";
	std::string text = governorName + " is away from " + townName + ". Administrative XP and town benefits pause at dawn.";
	if(newHorizonsGovernors::canWorkOnProject(*away))
		text += " Eligible project work can still advance inside this town's own jurisdiction.";
	else if(!away->cb->getGovernorProject(away->id).empty())
		text += " The active project also pauses outside this town's own jurisdiction.";
	return text + " End the turn anyway?";
}

std::optional<std::string> governorReminder(const std::vector<const CGTownInstance *> & towns)
{
	const CGTownInstance * awayTown = nullptr;
	for(const auto * town : towns)
	{
		const auto * governor = newHorizonsEstates::townSteward(*town);
		if(!governor || newHorizonsGovernors::isServing(*town))
			continue;
		if(!awayTown || town->governorResearch.activeSpell.hasValue())
			awayTown = town;
		if(town->governorResearch.activeSpell.hasValue())
			break;
	}
	if(awayTown)
	{
		const auto * governor = newHorizonsEstates::townSteward(*awayTown);
		MetaString text = MetaString::createFromTextID(awayTown->governorResearch.activeSpell.hasValue()
			? "new-horizons.governors.reminder.project" : "new-horizons.governors.reminder.away");
		text.replaceTextID(governor->getNameTextID());
		text.replaceTextID(awayTown->getNameTextID());
		return text.toString(&GAME->translator());
	}
	return std::nullopt;
}
}

std::optional<std::string> pendingReminder(const PlayerState & player)
{
	auto heroes = player.getHeroes();
	auto towns = player.getTowns();
	std::ranges::sort(heroes, {}, &CGHeroInstance::id);
	std::ranges::sort(towns, {}, &CGTownInstance::id);
	if(!towns.empty() && !newHorizonsEstates::stewardsAvailable(*towns.front()->cb))
		return std::nullopt;
	if(!towns.empty() && newHorizonsGovernors::enabled(*towns.front()->cb))
	{
		const auto away = newHorizonsGovernors::projectsEnabled(*towns.front()->cb)
			? projectGovernorReminder(towns) : governorReminder(towns);
		if(away)
			return away;
		return governorVacancyReminder(towns, heroes);
	}
	const auto freeHero = std::ranges::find_if(heroes, [](const auto * hero)
	{
		return newHorizonsEstates::eligibleSteward(hero) && !newHorizonsEstates::stewardedTown(*hero);
	});
	if(freeHero == heroes.end())
		return std::nullopt;
	const auto unattended = std::ranges::find_if(towns, [](const auto * town)
	{
		return !newHorizonsEstates::townSteward(*town);
	});
	if(unattended == towns.end())
		return std::nullopt;
	MetaString text = MetaString::createFromTextID("new-horizons.economy.stewardship.endTurnReminder");
	text.replaceRawString(GAME->translator().translate((*unattended)->getNameTextID()));
	text.replaceRawString(GAME->translator().translate((*freeHero)->getNameTextID()));
	return text.toString(&GAME->translator());
}

void confirmEndTurn(const std::function<void()> & endTurn)
{
	const auto * player = GAME->interface()->cb->getPlayerState(GAME->interface()->playerID);
	const auto reminder = player && settings["adventure"]["stewardReminder"].Bool()
		? pendingReminder(*player) : std::nullopt;
	if(reminder)
		GAME->interface()->showYesNoDialog(*reminder, endTurn, nullptr);
	else
		endTurn();
}
}
