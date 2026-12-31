/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../battle/resistance/ResistanceMagic.h"

#include <vcmi/spells/Magic.h>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
class CSpell;
class IBonusBearer;
class JsonNode;
namespace battle { class Unit; }
namespace spells { class Caster; class Mechanics; }

namespace resistance
{
/// The one place that describes a spell's hit on a target for the resolver:
/// who answers for it, its level, the penetration of the cast and of the
/// target, the full bypass, and the Magic Resistance the battlefield adds.
/// No caller adds up the sources itself.
///
/// Empty when the battle's captured rules do not opt in to the Resistance
/// rules or the spell is not magical; the caller then takes the older path.
/// The record comes back resolved: usedBasisPoints and grounded are set.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitFor(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster * caster, spells::Mode mode, const battle::Unit & target);

/// The same from the mechanics of the cast, for the paths that hold no mode:
/// a hero's own cast, the copy a mirror turned (a hero spell of its level,
/// without the hero's perks), a trigger of an obstacle, or a creature's cast.
/// A Runic share is none of these: it is returned damage, never grounded, and
/// meets only the Magic Resistance of the stack that receives it.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitFor(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Mechanics & mechanics, const battle::Unit & target);

/// The same for the spill of overkill onto another stack: the cast with its points, but the stack keeps its
/// Magic Resistance even if the spell ignores it (CSpell::ignoresMagicResistance).
DLL_LINKAGE std::optional<MagicHitRecord> magicHitForSpill(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Mechanics & mechanics, const battle::Unit & target);

/// Who left a damage that lands later: a hero's cast exactly when the effect
/// recorded one as it was created. The record is the node every such effect
/// keeps from its cast; no other reading of "whose damage" is allowed.
DLL_LINKAGE bool leftByHeroCast(const JsonNode * capturedByCast);

/// Damage a stored effect deals later, with no cast of its own: a tick, a
/// delayed judgment, a trigger of a status. A hero spell of its level when
/// leftByHeroCast() says so; it carries only what is stored on the target, the
/// points the cast captured are not fed yet.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitForDelayed(const CBattleInfoCallback & battle, const CSpell & spell,
	const JsonNode * capturedByCast, const battle::Unit & target);

/// More damage of a hero's cast that is still resolving: a discharge, an
/// overflow. Only a genuine hero cast reaches these, so it is a hero spell of
/// its level; it carries none of the points of the cast.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitForCastRemainder(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target);

/// A share of damage another stack already took after its own Magic
/// Resistance: the Soul Chain link. It is not reduced or grounded again.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitForShare(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target);

/// The Runic return of damage a stack's Magic Resistance kept out of a spell:
/// origin REFLECTED, no penetration, never grounded here: RunicReturn leaves out
/// a receiver the cast itself could not hurt. The receiver's own Magic
/// Resistance reduces it.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitForReturn(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target);

/// A spell named as a full bypass: Force Lance. Its record meets no Magic
/// Resistance whatever the penetration cap, and Spell Grounding does not stop
/// it. Only a spell whose rule says so may ask for this.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitForFullBypass(const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & target);

/// The Magic Resistance that magical damage without a spell meets: a creature's
/// ability, a burn, an ignition, the fire of a gate. Nobody cast it, so nothing
/// grounds it and no cast adds penetration; what is stored on the target and
/// the rows of the battlefield count. Empty when the captured rules do not opt
/// in; the caller then takes its older reduction. A burn names its element,
/// so the target's protection against it counts.
DLL_LINKAGE std::optional<int32_t> magicResistanceForAbility(const CBattleInfoCallback & battle, const battle::Unit & target,
	SpellDamageElement element = SpellDamageElement::NONE);

/// The Magic Resistance a magical creature attack meets: a shot or a blow that
/// is not physical, and the magical half of a split shot. The attacker's own
/// penetration counts, with the points only this attack has.
/// A Magic Shot says so; it is not a spell and nothing grounds it.
DLL_LINKAGE std::optional<int32_t> magicResistanceForAttack(const CBattleInfoCallback & battle, const battle::Unit * attacker,
	const battle::Unit & defender, int64_t penetrationOfTheAttackBasisPoints, bool magicShot = false);

/// The same resolution with its named sources, for the interface and the log.
DLL_LINKAGE std::optional<Breakdown> magicBreakdownForAttack(const CBattleInfoCallback & battle, const battle::Unit * attacker,
	const battle::Unit & defender, int64_t penetrationOfTheAttackBasisPoints, bool magicShot = false);

/// The Magic Resistance a stack shows in battle: what a magical hit without
/// any penetration meets, the rows of the battlefield included. Empty when
/// the captured rules do not opt in; the caller then shows the older number.
DLL_LINKAGE std::optional<int32_t> shownMagicResistance(const CBattleInfoCallback & battle, const battle::Unit & target);

/// The same for any bearer, with the share of the battlefield given by the
/// caller: none outside a battle.
DLL_LINKAGE std::optional<int32_t> shownMagicResistance(const JsonNode & magicRules, const IBonusBearer & bearer,
	int64_t situationalBasisPoints = 0);
}

VCMI_LIB_NAMESPACE_END
