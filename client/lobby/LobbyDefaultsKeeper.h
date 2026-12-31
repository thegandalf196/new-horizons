/*
 * LobbyDefaultsKeeper.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "NewHorizonsLobbyDefaults.h"

struct StartInfo;

/// Carries the player's stored options ("Use as default") into one lobby, and back into the settings
/// file when they change. It belongs to the lobby, so it works while the Options window is closed.
class LobbyDefaultsKeeper
{
	newHorizonsLobbyDefaults::LobbySession optionsSession;
	newHorizonsLobbyDefaults::TimerSession timerSession;

public:
	explicit LobbyDefaultsKeeper(std::optional<tournament::Request> match);

	/// Call on every lobby update of a host's new game.
	void update(const StartInfo & start);

	static bool isKept();
	/// The player checks or unchecks "Use as default".
	static void keep(bool on, const StartInfo & start);
	/// Every page of the Options window returns to the options of the game itself.
	static void restoreBuiltIn(const StartInfo & start);
	static bool isBuiltIn(const StartInfo & start);
};
