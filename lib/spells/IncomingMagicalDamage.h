/*
 * IncomingMagicalDamage.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once
#include "../../Global.h"
#include <cstdint>

namespace battle { class Unit; }
struct BattleAttackInfo;
struct DamageEstimation;
enum class SpellDamageElement : int8_t;
namespace spells
{
/// Nonnegative all-magical incoming vulnerability; exact spell subtypes are excluded.
DLL_LINKAGE int64_t incomingMagicalDamagePercent(const battle::Unit & target);
/// The all-magical vulnerability as arithmetic: damage raised by the percent,
/// rounded down, without overflow.
DLL_LINKAGE int64_t scaleIncomingMagicalDamage(int64_t damage, int64_t percent);
/// Apply once to already mitigated magical damage, before any final damage cap.
/// Physical callers must not use this function.
DLL_LINKAGE int64_t applyIncomingMagicalDamageModifier(const battle::Unit & target, int64_t damage);
/// Target elemental vulnerability, without spell/caster identity or all-magical scaling.
DLL_LINKAGE int64_t applyIncomingElementalDamageModifier(const battle::Unit & target, SpellDamageElement element, int64_t damage);
/// The unit takes no damage of this element (its modifiers add up to -100% or less).
DLL_LINKAGE bool immuneToElementDamage(const battle::Unit & target, SpellDamageElement element);
/// Intrinsic magical reduction and incoming vulnerability for otherwise raw abilities.
DLL_LINKAGE int64_t adjustUnmitigatedMagicalDamage(const battle::Unit & target, int64_t damage);
/// Final post-calculator magical creature stage; preserves physical results and damage caps.
/// Under the Resistance rules the calculator applied the vulnerability itself,
/// before the Magic Resistance of the attack, and this stage changes nothing.
DLL_LINKAGE void applyIncomingMagicalCreatureDamage(const BattleAttackInfo & attack, DamageEstimation & damage);
}
