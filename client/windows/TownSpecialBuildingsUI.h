/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/Point.h"
#include "../../lib/constants/EntityIdentifiers.h"

#include <memory>
#include <vector>

class CButton;
class CGTownInstance;

namespace townSpecialBuildingsUI
{
/// Built unique/special town buildings suitable for quick access from the town panel.
std::vector<BuildingID> collectSpecialBuildings(const CGTownInstance & town);

/// Handles clicking a manual-visit rewardable town building (e.g. Gates of Hell, Arcane Reservoir)
/// with clear visiting-hero guidance, visit status, and confirmation before spending weekly charges.
void enterRewardable(const CGTownInstance & town, BuildingID building);

/// Creates the 48x28 town right-column button for quick access to built special buildings.
std::shared_ptr<CButton> makeTownSpecialBuildingButton(Point position, const CGTownInstance & town);
}
