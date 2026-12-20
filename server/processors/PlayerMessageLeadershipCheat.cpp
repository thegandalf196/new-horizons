/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "PlayerMessageProcessor.h"
#include "../CGameHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/networkPacks/PacksForClient.h"

bool PlayerMessageProcessor::handleLeadershipCheat(const std::string & cheatName,
	PlayerColor player, const std::vector<std::string> & arguments)
{
	const auto & aliases = cheatConfig["matchCheats"]["leadershipBypass"].Vector();
	if(std::none_of(aliases.begin(), aliases.end(), [&](const auto & alias)
		{ return alias.String() == cheatName; }))
		return false;
	auto & state = gameHandler->gameState();
	const auto humanPlayers = std::count_if(state.players.begin(), state.players.end(),
		[](const auto & entry) { return entry.second.human; });
	if(!arguments.empty() || !player.isValidPlayer() || humanPlayers != 1
		|| !state.actingPlayers.contains(player) || !state.currentBattles.empty()
		|| !state.getPlayerState(player)->human)
	{
		broadcastSystemMessage("Use nhnoleadership without arguments during your adventure turn in a single-player match.");
		return true;
	}
	PlayerCheated change;
	change.player = player;
	change.leadershipBypass = !state.leadershipBypass;
	gameHandler->sendAndApply(change);
	broadcastSystemMessage(*change.leadershipBypass
		? "Leadership bypass ON: all armies fight at 100% Leadership efficiency."
		: "Leadership bypass OFF: normal Leadership efficiency applies.");
	return true;
}
