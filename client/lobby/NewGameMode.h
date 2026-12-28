/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/tournament/Tournament.h"

#include <cstdint>
#include <optional>

/// What the player chose under New Game in the main menu. The lobby keeps it until it closes.
enum class NewGameMode : std::uint8_t
{
	CLASSIC,
	TOURNAMENT,
	BATTLE
};

/// The match a lobby of this mode asks for when it opens; nothing outside Tournament.
inline std::optional<tournament::Request> openingTournament(NewGameMode mode)
{
	if(mode == NewGameMode::TOURNAMENT)
		return tournament::Request::withDefaults();
	return std::nullopt;
}
