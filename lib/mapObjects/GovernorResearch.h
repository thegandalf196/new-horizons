/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../ResourceSet.h"
#include "../int3.h"

#include <vector>

class CGHeroInstance;
class CGTownInstance;
class IGameInfoCallback;

namespace newHorizonsGovernors
{
struct ResearchQuote
{
	ResourceSet cost;
	int days;
};

DLL_LINKAGE bool enabled(const IGameInfoCallback & callback);
DLL_LINKAGE int radius(const CGTownInstance & town);
DLL_LINKAGE bool containsTile(const CGTownInstance & town, const int3 & tile);
DLL_LINKAGE bool isInside(const CGTownInstance & town, const CGHeroInstance & hero);
DLL_LINKAGE bool canAppoint(const CGTownInstance & town, const CGHeroInstance & hero);
DLL_LINKAGE bool isServing(const CGTownInstance & town);
DLL_LINKAGE bool eligibleResearchSpell(const CGTownInstance & town, SpellID spell);
/// Active work may complete after another town source, such as Sage, reveals its spell.
DLL_LINKAGE bool canCompleteResearch(const CGTownInstance & town, SpellID spell);
DLL_LINKAGE std::vector<SpellID> candidates(const CGTownInstance & town);
DLL_LINKAGE ResearchQuote quote(int spellLevel);
}
