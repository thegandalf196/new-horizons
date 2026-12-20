/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../windows/CreatureRangeText.h"
#include <cstdlib>
#include <iostream>

namespace
{
void require(bool value, const char * message)
{
	if(!value)
	{
		std::cerr << message << '\n';
		std::exit(EXIT_FAILURE);
	}
}
}

int main()
{
	using creatureRangeText::format;
	const std::string unlimited = "Unlimited";
	require(format({8, 4}, unlimited) == "8/4", "Maximum Range / Full-Strength Range");
	require(format({9, 9}, unlimited) == "9", "One number when no distance penalty applies within Range");
	require(format({3, 12}, unlimited) == "3", "Full strength never exceeds the maximum");
	require(format({0, 0}, unlimited) == "-", "No ranged attack");
	constexpr int none = GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;
	require(format({none, none}, unlimited) == unlimited, "A turret shoots without any limit");
	require(format({none, 10}, unlimited) == "Unlimited/10", "No Range limit, but a distance penalty beyond 10");
	return EXIT_SUCCESS;
}
