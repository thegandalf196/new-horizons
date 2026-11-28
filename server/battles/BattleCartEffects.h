/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
class CGameHandler;
class CBattleInfoCallback;
struct BattleAttackInfo;
struct BattleAttack;
namespace newHorizonsCartEffects
{
struct PrimaryHit
{
	uint32_t source = 0;
	uint32_t target = 0;
	int64_t hellforge = 0;
	int64_t poison = 0;
};
PrimaryHit preparePrimary(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	const BattleAttack & resolved);
void applyPrimary(CGameHandler & game, const CBattleInfoCallback & battle, const PrimaryHit & prepared);
}
