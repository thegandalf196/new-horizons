/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleHex.h"

class CBattleInfoCallback;
namespace battle { class Unit; }

namespace battleMeleeApproach
{
/// Query both proposed footprints without mutating units or erasing unrelated blockers.
DLL_LINKAGE bool isLongWeaponAttack(const CBattleInfoCallback & callback,
	const battle::Unit * attacker, const battle::Unit * defender,
	const BattleHex & attackerPosition, const BattleHex & defenderPosition);
}
