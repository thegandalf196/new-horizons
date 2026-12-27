/*
 * LobbyDifficultyRequest.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "LobbyDifficulty.h"

#include "../CServerHandler.h"
#include "../GameInstance.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/StartInfo.h"

namespace
{
std::string sessionOption(const std::string & name)
{
	const JsonNode & option = settings["session"][name];
	return option.isString() ? option.String() : std::string();
}

void waitUntilAdmitted(const std::string & name, const std::function<bool(const StartInfo &)> & admitted)
{
	for(int attempt = 0; attempt < 200 && !admitted(*GAME->server().si); ++attempt)
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	if(!admitted(*GAME->server().si))
		throw std::runtime_error(name + " request was not admitted by the host");
}
}

void lobbyDifficulty::applyCommandLineRequest()
{
	const std::string play = sessionOption("computerPlay");
	if(!play.empty())
	{
		const auto choice = difficultyChoices::computerPlayFromKey(play);
		if(!choice)
			throw std::runtime_error("Unknown --computer-play " + play + "; use pawn, knight, rook, queen or king");
		GAME->server().setDifficulty(static_cast<int>(*choice));
		waitUntilAdmitted("Computer's play", [choice](const StartInfo & start) { return start.getComputerPlay() == *choice; });
		logGlobal->info("Requested computer's play from the command line: %s", play);
	}

	const std::string resources = sessionOption("startingResources");
	if(!resources.empty())
	{
		const auto choice = difficultyChoices::startingResourcesFromKey(resources);
		if(!choice)
			throw std::runtime_error("Unknown --starting-resources " + resources + "; use lavish, ample, fair, meagre or none");
		GAME->server().setStartingResources(*choice);
		waitUntilAdmitted("Starting resources", [choice](const StartInfo & start) { return start.startingResources == *choice; });
		logGlobal->info("Requested starting resources from the command line: %s", resources);
	}
}
