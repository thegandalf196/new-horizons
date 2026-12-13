/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN

class CGHeroInstance;

namespace newHorizonsHeroes
{
struct DLL_LINKAGE ClassSkillOdd
{
	SecondarySkill skill = SecondarySkill::NONE;
	/// Registered key for a saved class row, otherwise the encoded identifier.
	std::string key;
	int weight = 0;
};

/// The class skill table a player may inspect for this hero: the saved class
/// weights (or the legacy class row), without foreign faction Skills and
/// without Skills the match Leadership mode hides. Shares are weight / sum.
DLL_LINKAGE std::vector<ClassSkillOdd> classSkillOdds(const CGHeroInstance & hero);
DLL_LINKAGE int totalWeight(const std::vector<ClassSkillOdd> & odds);
}

VCMI_LIB_NAMESPACE_END
