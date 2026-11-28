/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleUnitTurnReason.h"
namespace battle { class CUnitState; }
namespace tentRidersAI
{
void begin(battle::CUnitState & unit, BattleUnitTurnReason reason);
}
