/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/mapObjects/GovernorProjects.h"

#include <string>

class CGObjectInstance;

namespace governorProjectUI
{
std::string shortProjectEffect(newHorizonsGovernors::ProjectType type,
	const newHorizonsGovernors::ProjectQuote & quote, const CGObjectInstance * target);
}
