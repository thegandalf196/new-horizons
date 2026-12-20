/*
 * IncomingMagicalDamage.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once
#include "../../Global.h"
#include <cstdint>

namespace battle { class Unit; }
class IBonusBearer;
class CSpell;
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
/// With protectionInResistance an element protection (a total between -100%
/// and 0) is left to Magic Resistance, which counts it for this element's
/// damage; immunity and weakness still apply here.
DLL_LINKAGE int64_t applyIncomingElementalDamageModifier(const battle::Unit & target, SpellDamageElement element, int64_t damage,
	bool protectionInResistance = false);
/// The summed ELEMENTAL_SPELL_DAMAGE_RECEIVED of this element: -50 protects by
/// half, +25 is a weakness, -100 or less is immunity. 0 for no element.
DLL_LINKAGE int64_t incomingElementPercent(const IBonusBearer & target, SpellDamageElement element);
/// The protection against this element as Magic Resistance basis points: the
/// element value alone, 0 for immunity, a weakness or no element.
DLL_LINKAGE int32_t elementProtectionBasisPoints(const IBonusBearer & target, SpellDamageElement element);
/// The unit takes no damage of this element (its modifiers add up to -100% or less).
DLL_LINKAGE bool immuneToElementDamage(const battle::Unit & target, SpellDamageElement element);
/// This damage spell's hit cannot hurt the unit: it is immune to the spell's
/// element and the spell does not pierce immunities. A rider that comes with
/// the hit (a chill, a mark) does not land on such a unit either.
DLL_LINKAGE bool immuneToDamageOf(const CSpell & spell, const battle::Unit & target);
/// Intrinsic magical reduction and incoming vulnerability for otherwise raw abilities.
DLL_LINKAGE int64_t adjustUnmitigatedMagicalDamage(const battle::Unit & target, int64_t damage);
/// Final post-calculator magical creature stage; preserves physical results and damage caps.
/// Under the Resistance rules the calculator applied the vulnerability itself,
/// before the Magic Resistance of the attack, and this stage changes nothing.
DLL_LINKAGE void applyIncomingMagicalCreatureDamage(const BattleAttackInfo & attack, DamageEstimation & damage);
}
