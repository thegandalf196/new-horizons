/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"

class Calendar;

/// The Foundry project was retired with Ammo Cart Stores. Saved ranks and weekly
/// receipts still load and stay inert. Its week number remains the shared weekly
/// allowance calendar of the other Governor projects.
namespace newHorizonsGovernors
{
DLL_LINKAGE int foundryWeek(const Calendar & calendar);
}
