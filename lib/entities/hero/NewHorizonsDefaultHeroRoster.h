/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../constants/EntityIdentifiers.h"
#include "../../json/JsonNode.h"
#include <set>

namespace newHorizonsHeroes
{
/// Row shape only, so the shipped rules validate without game data.
DLL_LINKAGE void validateDefaultHeroRosterReplacements(const JsonNode & revised);
/// Fresh installed defaults only; resolves and checks both hero identities. Explicit map allowlists and saved pools never call this.
DLL_LINKAGE void applyDefaultHeroRosterReplacements(std::set<HeroTypeID> & defaults, const JsonNode & development);
}
