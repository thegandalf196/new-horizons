/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/IBattleInfoCallback.h"
#include "../../lib/battle/BattleAction.h"

#include <optional>
#include <utility>

struct BattleAttackInfo;
class CBattleInfoCallback;
class CStack;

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
/// Cannibalism: the Health devouring `corpse` would give back the Gnolls, in army value; their
/// fallen come back for good, so it counts in full.
double devourValue(const battle::Unit & gnolls, const battle::Unit & corpse);
/// The best corpse the Gnolls can devour this activation (walking next to it if they must) and
/// its value; none without Cannibalism, a corpse in reach or anything to regain.
std::optional<std::pair<BattleAction, double>> devourChoice(const CBattleInfoCallback & battle, const CStack & gnolls);
}
