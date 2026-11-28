/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

class CGHeroInstance;

namespace newHorizonsEquipment
{
/// The item's manufacturing faction follows it through inventory exchanges.
DLL_LINKAGE FactionID manufacture(const CGHeroInstance * hero, ArtifactPosition slot);
}
