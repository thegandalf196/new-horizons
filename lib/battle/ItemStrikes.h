/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
struct BattleAttackInfo;
struct Bonus;

/// What items add to the attacks of creatures.
namespace itemStrikes
{
/// Additional damage of the attacker's first melee attack in this battle, percent.
DLL_LINKAGE int32_t firstMeleeDamagePercent(const BattleAttackInfo & attack);
/// Additional damage of a retaliation while the stack Holds, percent.
DLL_LINKAGE int32_t holdingRetaliationPercent(const BattleAttackInfo & attack);
/// The marker that a stack carries after that attack, for a hit that landed; it comes from no item.
DLL_LINKAGE std::optional<Bonus> spentFirstMelee(const BattleAttackInfo & attack);
}
