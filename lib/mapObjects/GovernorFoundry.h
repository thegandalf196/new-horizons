/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"

class Calendar;

namespace newHorizonsGovernors
{
std::optional<ProjectQuote> foundryProjectQuote(const CGTownInstance & town);
DLL_LINKAGE int foundryWeek(const Calendar & calendar);
DLL_LINKAGE int foundryStoresRemaining(const CGTownInstance & town);
}
