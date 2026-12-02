/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"

class CStack;
class IBattleInfo;

namespace newHorizonsQuartermasterTent
{
/// Battle-start Tent bonuses of the owning hero's Quartermaster perks:
/// Swift Orderlies (+3 Initiative) and Reinforced Pavilion (+50% maximum HP).
/// Applied once to the newly generated war-machine stack, before its health starts.
DLL_LINKAGE void apply(const IBattleInfo & battle, CStack & stack);
}
