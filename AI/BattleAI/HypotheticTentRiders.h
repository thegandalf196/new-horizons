/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleUnitTurnReason.h"
#include <cstdint>
class HypotheticBattle;
class StackWithBonuses;
struct BattleAttackInfo;
/// Forecast mirror of the Shaman's Yurt tonic (server/battles/BattleTentRiders.cpp).
namespace tentRidersAI
{
void begin(StackWithBonuses & unit, BattleUnitTurnReason reason);
/// The attacker's own melee primary strike, which may spend an armed tonic.
bool tonicStrike(const HypotheticBattle & battle, const BattleAttackInfo & hit);
/// After that strike removed removedHP: restore the tonic's share, wounds first.
void resolveTonic(HypotheticBattle & battle, uint32_t attacker, int64_t removedHP);
}
