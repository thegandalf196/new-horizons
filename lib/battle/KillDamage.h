/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsOrdinaryStrike.h"

namespace battle { class Unit; }

/// A stack that kills hits harder for the rest of the battle (BonusType::KILL_DAMAGE).
namespace killDamage
{
/// The gain of one blow that killed enemies; empty when the stack has no such bonus or already has the most.
newHorizonsOrdinaryStrike::EffectPlan gain(const battle::Unit & attacker);
}
