/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <memory>
#include <vector>
struct Bonus;
class CGHeroInstance;
namespace battle { class Unit; }
namespace newHorizonsRunicReflection
{
inline constexpr auto POLICY_KEY = "runicReflectionPolicyVersion";
/// Above zero for a stack with Runic Endurance; see newHorizonsRunicReturn for the rule.
DLL_LINKAGE int nativeChance(const battle::Unit & unit);
/// Cold hero-bonus preparation. Native creature resistance remains unchanged.
DLL_LINKAGE std::vector<std::shared_ptr<Bonus>> preparedBonuses(const CGHeroInstance & hero);
}
