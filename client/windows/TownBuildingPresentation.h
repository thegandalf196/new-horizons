/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <string>

class CGTownInstance;
class CBuilding;

namespace townBuildingPresentation
{
std::string description(const CGTownInstance & town, const CBuilding & building);
}
