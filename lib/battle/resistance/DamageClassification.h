/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "DamageKind.h"
#include "ResistanceTypes.h"

#include "../BattleAttackInfo.h"
#include "../UnitShieldState.h"

#include <optional>

VCMI_LIB_NAMESPACE_BEGIN

/// The one place that turns what a producer knows into a damage kind. Nothing
/// here changes a damage number: protection still follows the existing rules
/// until the Resistance cutover reads these kinds.
namespace battle
{
/// Class of a creature's attack. A spell-like shot is still magical here,
/// because the class also decides which shields absorb the hit; reclassifying
/// such shots as ranged belongs to the cutover and changes behaviour.
constexpr DamageClass strikeDamageClass(bool physicalDamage, bool shooting)
{
	if(!physicalDamage)
		return DamageClass::MAGICAL;
	return shooting ? DamageClass::RANGED : DamageClass::MELEE;
}

inline DamageClass strikeDamageClass(const BattleAttackInfo & attack)
{
	return strikeDamageClass(attack.physicalDamage, attack.shooting);
}

constexpr DamageKind damageKind(DamageClass damageClass)
{
	switch(damageClass)
	{
	case DamageClass::MELEE: return DamageKind::MELEE;
	case DamageClass::RANGED: return DamageKind::RANGED;
	case DamageClass::MAGICAL: return DamageKind::MAGIC;
	default: return DamageKind::UNCLASSIFIED;
	}
}

constexpr DamageKind damageKind(const DamageContext & context)
{
	return damageKind(context.damageClass);
}

/// Attacks, retaliations, war machine and tower shots: the seam of
/// CBattleInfoCallback::calculateDmgRange. A retaliation is not a shot, so it
/// is melee without a rule of its own. An attack that names its kind keeps it
/// whatever its animation or physicalDamage flag say.
inline DamageKind damageKind(const BattleAttackInfo & attack)
{
	return attack.damageKind.value_or(damageKind(strikeDamageClass(attack)));
}

/// Damage of a spell or of an effect delivered as one: the seam of
/// CSpell::adjustRawDamage. A non-magical effect (a moat, a physical ability)
/// is neither a blow nor a shot.
constexpr DamageKind spellDamageKind(bool magicalEffect)
{
	return magicalEffect ? DamageKind::MAGIC : DamageKind::UNCLASSIFIED;
}
}

namespace resistance
{
/// The Resistance that answers a damage kind; none for unclassified damage.
constexpr std::optional<Kind> kindFor(battle::DamageKind damage)
{
	switch(damage)
	{
	case battle::DamageKind::MELEE: return Kind::MELEE;
	case battle::DamageKind::RANGED: return Kind::RANGED;
	case battle::DamageKind::MAGIC: return Kind::MAGIC;
	default: return std::nullopt;
	}
}
}

VCMI_LIB_NAMESPACE_END
