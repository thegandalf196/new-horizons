/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

/// What earlier strikes of the same attack used up, for a forecast that follows them without
/// changing the battle: the side's first strike of the round, its first physical strike, and a
/// lucky strike of the striking unit.
struct LuckStrikesSpent
{
	bool sideStruck = false;
	bool sidePhysicalStruck = false;
	bool unitLucky = false;
};
