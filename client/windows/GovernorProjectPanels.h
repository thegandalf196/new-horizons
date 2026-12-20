/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

#include <memory>
#include <string>
#include <vector>

class CGTownInstance;
class CIntObject;

namespace governorProjectUI
{
std::string windowStateKey(const CGTownInstance & town);
void buildGovernorPanels(const CGTownInstance & town, std::vector<std::shared_ptr<CIntObject>> & widgets);
}
