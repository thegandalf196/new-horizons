/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CGHeroInstance;
class CGameHandler;
struct BattleResult;

/// What items of the winner bring after a battle.
namespace itemVictoryRewards
{
/// Gold for the enemy creatures that fell: a percentage of their price, up to the limit of the item.
int64_t goldForFallen(const CGHeroInstance & winner, const BattleResult & result);
/// Movement for a victory within a number of rounds, once a day.
int32_t movementForQuickVictory(const CGHeroInstance & winner, int32_t rounds);
void grant(CGameHandler & handler, const CGHeroInstance & winner, const BattleResult & result, int32_t rounds);
}
