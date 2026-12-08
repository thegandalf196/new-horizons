/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"

class CStack;
class IBattleInfo;

namespace newHorizonsQuartermasterTent
{
/// Battle-start Cart and Tent bonuses of the owning hero: the hit markers that Supply,
/// Well-Stocked (Cart) and Reinforced Pavilion (Tent) add to the base two, and
/// Swift Orderlies (+3 Tent Initiative). Applied once to the newly generated
/// war-machine stack, before its health starts.
DLL_LINKAGE void apply(const IBattleInfo & battle, CStack & stack);
}
