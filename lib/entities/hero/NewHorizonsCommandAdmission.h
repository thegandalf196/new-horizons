/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsCommandState.h"
#include "../../battle/NewHorizonsWarfare.h"

namespace newHorizonsHeroes
{
DLL_LINKAGE void validateCommandOverrides(const JsonNode & overrides);
DLL_LINKAGE void validateCommandCrossover(const JsonNode & hero);
}
