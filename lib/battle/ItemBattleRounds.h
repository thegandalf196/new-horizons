/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
class BattleInfo;

/// Effects of items that change from round to round.
namespace itemBattleRounds
{
/// Called when a round has begun, with the number of the new round in the battle.
DLL_LINKAGE void advance(BattleInfo & battle);
}
