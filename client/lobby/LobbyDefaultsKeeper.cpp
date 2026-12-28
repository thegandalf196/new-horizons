/*
 * LobbyDefaultsKeeper.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "LobbyDefaultsKeeper.h"
#include "NewHorizonsOptionsRows.h"

#include "../CServerHandler.h"
#include "../GameInstance.h"
#include "../mainmenu/CMainMenu.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/StartInfo.h"
#include "../../lib/json/JsonNode.h"

using namespace newHorizonsLobbyDefaults;

namespace
{
Company company()
{
	return GAME->server().loadMode == ELoadMode::MULTI ? Company::OTHER_PEOPLE : Company::ALONE;
}

JsonNode storedNode()
{
	// A hand-edited settings file may hold anything here; the readers validate the node itself.
	const JsonNode & section = settings["newHorizons"];
	return section.isStruct() ? section["lobbyDefaults"] : JsonNode();
}

void store(const JsonNode & node)
{
	Settings stored = settings.write["newHorizons"]["lobbyDefaults"];
	stored->Struct() = node.Struct();
}

/// Extra Options remembered by earlier versions move to the stored defaults once, and leave their old place.
void carryOverRememberedExtraOptions()
{
	const JsonNode remembered = persistentStorage["startExtraOptions"];
	if(!remembered.isStruct() || (!remembered["singlePlayer"].isStruct() && !remembered["multiPlayer"].isStruct()))
		return;
	if(const auto node = withRememberedExtraOptions(storedNode(), remembered))
		store(*node);
	Settings old = persistentStorage.write["startExtraOptions"];
	old->Struct().erase("singlePlayer");
	old->Struct().erase("multiPlayer");
}
}

LobbyDefaultsKeeper::LobbyDefaultsKeeper(std::optional<tournament::Request> match)
	: optionsSession(std::move(match))
{
	carryOverRememberedExtraOptions();
}

void LobbyDefaultsKeeper::update(const StartInfo & start)
{
	const auto node = storedNode();
	const auto options = optionsSession.update(start.extraOptionsInfo, read(node, company()));
	const auto timers = timerSession.update(start.turnTimerInfo, readTimers(node));
	if(options.request)
		GAME->server().setExtraOptionsInfo(*options.request);
	if(timers.request)
		GAME->server().setTurnTimerInfo(*timers.request);
	// A battle starts with the player's default but offers no way to change it.
	if(!NewHorizonsOptionsRow::canChangeStartOptions())
		return;
	if(options.store)
		store(write(*options.store, company(), storedNode()));
	if(timers.store)
		store(writeTimers(*timers.store, storedNode()));
}

bool LobbyDefaultsKeeper::isKept()
{
	return read(storedNode(), company()).has_value();
}

void LobbyDefaultsKeeper::keep(bool on, const StartInfo & start)
{
	store(on ? writeTimers(start.turnTimerInfo, write(capture(start.extraOptionsInfo), company(), storedNode())) : cleared());
}

void LobbyDefaultsKeeper::restoreBuiltIn(const StartInfo & start)
{
	NewHorizonsOptionsRow::submit([](ExtraOptionsInfo & info) { newHorizonsLobbyDefaults::restoreBuiltIn(info, company()); });
	if(!(start.turnTimerInfo == TurnTimerInfo()))
		GAME->server().setTurnTimerInfo(TurnTimerInfo());
	if(!(start.simturnsInfo == SimturnsInfo()))
		GAME->server().setSimturnsInfo(SimturnsInfo());
}

bool LobbyDefaultsKeeper::isBuiltIn(const StartInfo & start)
{
	return newHorizonsLobbyDefaults::isBuiltIn(start.extraOptionsInfo, company())
		&& start.turnTimerInfo == TurnTimerInfo() && start.simturnsInfo == SimturnsInfo();
}
