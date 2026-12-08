/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/mapObjects/ElementalNexus.h"

class CCallback;
class CGTownInstance;

namespace NK2AI
{
/// Weekly value of a mode: growth bonus times the AI value of each Elemental line's best recruitable form.
int64_t elementalNexusModeValue(const CGTownInstance & town, newHorizonsElementalNexus::Mode mode);
/// The mode the AI wants: the current one unless another is strictly more valuable.
newHorizonsElementalNexus::Mode preferredElementalNexusMode(const CGTownInstance & town);
/// Request a legal mode change for each owned Conflux town whose Nexus would gain value.
void focusElementalNexuses(CCallback & callback, PlayerColor owner);
}
