/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/NewHorizonsCartEffects.h"
class CGameHandler;
class CBattleInfoCallback;
struct BattleAttackInfo;
struct BattleAttack;
namespace newHorizonsCartEffects
{
PrimaryHit preparePrimary(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	const BattleAttack & resolved);
void applyPrimary(CGameHandler & game, const CBattleInfoCallback & battle, const PrimaryHit & prepared);
}
