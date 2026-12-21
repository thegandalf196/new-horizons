/* New Horizons bug report trail. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "BugReportTrail.h"
#include "BugReportContext.h"

#include "../GameEngine.h"
#include "../CServerHandler.h"
#include "../GameInstance.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/StartInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/rmg/CMapGenOptions.h"
#include "../../lib/rmg/CRmgTemplate.h"

namespace bugReport
{
namespace
{
const char * onOff(bool value)
{
	return value ? "on" : "off";
}
}

void noteAction(const std::string & phrase)
{
	logGlobal->info("%s%s", ACTION_MARK, phrase);
}

void noteContext(const std::string & key, const std::string & value)
{
	logGlobal->info("%s%s: %s", CONTEXT_MARK, key, value);
}

void noteDate(const CCallback & game)
{
	const auto calendar = game.getCalendar();
	noteContext("Date", "month " + std::to_string(calendar.getMonth()) + ", week " + std::to_string(calendar.getWeek())
		+ ", day " + std::to_string(calendar.getDayOfWeek()) + " (day " + std::to_string(calendar.getCurrentDay()) + ")");
}

void noteGame(const CCallback & game)
{
	const auto * start = game.getStartInfo();
	const auto * header = game.getMapHeader();
	if(!start || !header)
		return;

	// A saved game keeps the start information of the game it continues; only
	// the request that opened this session says a save was chosen from the menu.
	const auto requested = GAME->server().si;
	noteAction(requested && requested->mode == EStartMode::LOAD_GAME ? "game load " + requested->mapname : std::string("game opened"));

	const auto size = game.getMapSize();
	const std::string dimensions = std::to_string(size.x) + "x" + std::to_string(size.y) + (size.z > 1 ? ", two levels" : ", one level");
	if(start->mapGenOptions)
	{
		const auto * mapTemplate = start->mapGenOptions->getMapTemplate();
		noteContext("Map", "random map, template " + (mapTemplate ? mapTemplate->getName() : std::string("unknown")) + ", " + dimensions);
	}
	else
		noteContext("Map", header->name.toString(&GAME->translator()) + ", " + dimensions);

	int humans = 0;
	int computers = 0;
	for(const auto & info : start->playerInfos)
		(info.second.isControlledByHuman() ? humans : computers) += 1;
	noteContext("Players", std::string(humans > 1 ? "hot seat, " : "single-player, ") + std::to_string(humans) + " human, "
		+ std::to_string(computers) + " computer");

	const auto & settings = game.getSettings();
	noteContext("Options", std::string("Leadership ") + leadershipModes::key(game.getLeadershipMode())
		+ ", Town Development " + onOff(settings.getBoolean(EGameSettings::TOWNS_GOVERNORS))
		+ ", March " + onOff(game.isDaysMarchEnabled())
		+ ", Caravans " + onOff(game.caravansEnabled())
		+ ", neutral armies " + std::to_string(settings.getInteger(EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT)) + "%"
		+ ", recruitment growth " + std::to_string(settings.getInteger(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT)) + "%");

	const auto screen = ENGINE->screenDimensions();
	noteContext("Screen", std::to_string(screen.x) + "x" + std::to_string(screen.y));
	// A new game has no date until its first turn starts.
	if(game.getCalendar().getCurrentDay() > 0)
		noteDate(game);
}
}
