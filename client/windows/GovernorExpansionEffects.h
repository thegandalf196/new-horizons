/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/mapObjects/GovernorProjects.h"

#include <optional>
#include <string>

class CGObjectInstance;

namespace governorProjectUI
{
/// Short picker effects of the provisional expansion projects and the growth Fishery;
/// nothing for every other project.
std::optional<std::string> expansionProjectEffect(newHorizonsGovernors::ProjectType type,
	const newHorizonsGovernors::ProjectQuote & quote, const CGObjectInstance * target);
}
