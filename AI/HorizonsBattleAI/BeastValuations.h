/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/IBattleInfoCallback.h"

struct BattleAttackInfo;

/// What Handling of Hazardous Beasts changes in the value of an action; the choice loop adds
/// these to its ordinary estimates.
namespace horizonsCombat
{
/// Immortal Flesh undoes damage that kills none and heals the top survivor: only the creatures
/// a hit kills last.
DamageRange lastingDamage(const battle::Unit & target, const DamageRange & damage);
/// Parasitism: infesting a fresh organic enemy is worth part of the flies its dead would hatch.
double parasitismValue(const BattleAttackInfo & attack, int64_t expectedDamage);
/// Oviposition: Holding lays a clutch that hatches Wyverns at the next activation.
double clutchValue(const battle::Unit & wyverns);
}
