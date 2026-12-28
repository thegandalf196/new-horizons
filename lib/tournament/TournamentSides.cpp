/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TournamentSides.h"

#include "../StartInfo.h"

namespace
{
/// The player's seat, or the first one when only the computer plays.
PlayerColor firstSide(const StartInfo & start)
{
	const auto human = std::ranges::find_if(start.playerInfos, [](const auto & seat) { return seat.second.isControlledByHuman(); });
	return human != start.playerInfos.end() ? human->first : start.playerInfos.begin()->first;
}

PlayerColor secondSide(const StartInfo & start, PlayerColor first, const std::optional<PlayerColor> & chosen)
{
	if(chosen && *chosen != first && start.playerInfos.contains(*chosen))
		return *chosen;
	return std::ranges::find_if(start.playerInfos, [first](const auto & seat) { return seat.first != first; })->first;
}
}

std::optional<std::array<PlayerColor, 2>> tournament::requestedSides(const StartInfo & start)
{
	const auto & request = start.extraOptionsInfo.tournament;
	if(!request || start.playerInfos.size() < 2)
		return std::nullopt;
	const auto first = firstSide(start);
	return std::array{first, secondSide(start, first, request->rival)};
}
