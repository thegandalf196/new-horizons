/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../bonuses/Bonus.h"
#include <vector>
class IBattleState;
struct SetStackEffect;
namespace battle
{
/// Stamp new continuous groups together; duration refreshes retain their age.
DLL_LINKAGE void stampSpellGroupChronology(const IBattleState &, SetStackEffect &);
/// Historical age zero ties by stable spell ID, independently of graph/list order.
DLL_LINKAGE std::vector<SpellID> spellGroupsOldestFirst(const std::vector<Bonus> &);
}
