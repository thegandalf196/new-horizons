/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"

class CStack;
class IBattleInfo;

namespace newHorizonsQuartermasterTent
{
/// Battle-start Cart and Tent capacity from the owning hero's captured rules,
/// including Supply, Well-Stocked (Cart), Reinforced Pavilion (Tent), and
/// Swift Orderlies (+3 Tent Initiative). Historical captures also normalize the
/// installed creature's Health to their original marker capacity. Applied once
/// to the newly generated war-machine stack, before its health starts.
DLL_LINKAGE void apply(const IBattleInfo & battle, CStack & stack);
}
