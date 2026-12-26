/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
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
struct CreatureLoss
{
	CreatureID creature;
	int32_t count = 0;
};
/// The part that returns of the kind of creature whose losses were worth most.
CreatureLoss returning(const CGHeroInstance & winner, const BattleResult & result);
/// The part that returns of every kind of creature of low level.
std::vector<CreatureLoss> smallOnesReturning(const CGHeroInstance & winner, const BattleResult & result);
/// The Fortress creatures that return to a hero with the Homeland Regalia.
std::vector<CreatureLoss> beastsReturning(const CGHeroInstance & winner, const BattleResult & result);
/// Skeletons for the living kinds of which nothing is left. Read after the losses have been taken from the army.
int32_t skeletonsFromFallen(const CGHeroInstance & winner, const BattleResult & result);
void grant(CGameHandler & handler, const CGHeroInstance & winner, const BattleResult & result, int32_t rounds);
}
