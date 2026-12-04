/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../ResourceSet.h"

class CGTownInstance;

namespace newHorizonsGovernors
{
/// A single building's production before the player's income handicap.
/// Captured Hall rules affect its Gold component only.
DLL_LINKAGE ResourceSet buildingIncome(const CGTownInstance & town, BuildingID building);
}
