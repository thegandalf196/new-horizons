/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../ResourceSet.h"
#include <optional>
class CGHeroInstance;
class MetaString;
namespace newHorizonsHeroes
{
DLL_LINKAGE ResourceSet goldSnifferBonus(const ResourceSet & base, const CGHeroInstance * hero,
	std::optional<Obj> source);
DLL_LINKAGE void appendGoldSnifferBonus(MetaString & text, const ResourceSet & bonus);
DLL_LINKAGE int siegeSapperDefenseIgnorePercent(const CGHeroInstance * hero, int existingIgnore = 0);
DLL_LINKAGE int siegeSapperStructuralDamagePercent(const CGHeroInstance * hero);
}
