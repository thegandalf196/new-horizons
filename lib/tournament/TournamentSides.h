/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

struct StartInfo;

namespace tournament
{
/// The two seats that play the tournament a start asks for, the player's first. The match begins with
/// them, and the lobby shows the same. Nothing without a tournament or with fewer than two seats.
DLL_LINKAGE std::optional<std::array<PlayerColor, 2>> requestedSides(const StartInfo & start);
}
