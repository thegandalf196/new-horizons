/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StewardReminder.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/texts/MetaString.h"

#include <algorithm>

namespace stewardReminder
{
namespace
{
std::optional<std::string> projectGovernorReminder(const std::vector<const CGTownInstance *> & towns)
{
	const CGTownInstance * away = nullptr;
	for(const auto * town : towns)
	{
		if(!newHorizonsEstates::townSteward(*town) || newHorizonsGovernors::isServing(*town))
			continue;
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
	if(!towns.empty() && newHorizonsGovernors::enabled(*towns.front()->cb))
		return newHorizonsGovernors::projectsEnabled(*towns.front()->cb)
			? projectGovernorReminder(towns) : governorReminder(towns);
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
