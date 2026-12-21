/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <vector>

class CCallback;
class CGTownInstance;

namespace horizons
{
/// A structure the town's build order has picked, with its rank in that order.
struct BuildingWish
{
	BuildingID id = BuildingID::NONE;
	int priority = 0;
	bool towardsHall = false;
};
/// The structures the town would build before anything it can pay today, held up only by
/// resources, highest rank first. Empty when the best payable structure ranks at least as high.
std::vector<BuildingWish> blockedBuildings(CCallback & cb, const CGTownInstance & town, int reserve);
}
