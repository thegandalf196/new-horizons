/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/army/CCommanderInstance.h"

namespace battleResults
{
/// Whether troops stay with the winner once the casualties are taken. Summoned creatures leave with the battle, so a
/// hero can win and have nobody left. Such a hero leaves the map like one that retreats.
inline bool hasArmyLeft(const CGHeroInstance & winner)
{
	return winner.stacksCount() > 0 || (winner.getCommander() && winner.getCommander()->alive);
}
}
