/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

class CGTownInstance;

namespace elementalNexusUI
{
/// Opens the growth-mode chooser when the clicked building is a Conflux town's Elemental Nexus.
bool tryOpen(const CGTownInstance & town, BuildingID building);
}
