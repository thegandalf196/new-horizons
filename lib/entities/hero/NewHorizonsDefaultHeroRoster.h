/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../constants/EntityIdentifiers.h"
#include "../../json/JsonNode.h"
#include <set>

namespace newHorizonsHeroes
{
DLL_LINKAGE void validateDefaultHeroRosterReplacements(const JsonNode & revised);
/// Fresh installed defaults only. Explicit map allowlists and saved pools never call this.
DLL_LINKAGE void applyDefaultHeroRosterReplacements(std::set<HeroTypeID> & defaults, const JsonNode & development);
}
