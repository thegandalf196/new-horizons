/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"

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
/// The structure the town would build before anything it can pay today, held up only by resources.
/// None when the best payable structure ranks at least as high, or the town has built today.
BuildingWish blockedBuilding(CCallback & cb, const CGTownInstance & town, int reserve);
}
