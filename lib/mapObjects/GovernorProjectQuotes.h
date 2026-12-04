/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjects.h"
#include "../entities/creature/NewHorizonsCreatureCategoryRules.h"

namespace newHorizonsGovernors::detail
{
std::optional<newHorizonsCreatures::CreatureCategory> supportedDwellingCategory(const CGDwelling & dwelling, size_t row);
std::optional<ProjectQuote> mineProjectQuote(const CGTownInstance & town, const CGMine & mine, int level);
std::optional<ProjectQuote> dwellingProjectQuote(const CGTownInstance & town, const CGDwelling & dwelling, int level);
std::optional<ProjectQuote> townProjectQuote(const CGTownInstance & town, ProjectType type, SpellID spell);
}
