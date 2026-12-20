/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <string>

#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/texts/MetaString.h"

class CGTownInstance;
class CBuilding;

namespace townBuildingPresentation
{
std::string description(const CGTownInstance & town, const CBuilding & building);
/// Visit state of a built town-rewardable building for the visiting or garrisoned hero; empty when none applies.
MetaString visitStatus(const CGTownInstance * town, BuildingID building);
}
