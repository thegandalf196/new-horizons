/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../battle/resistance/ResistanceMagic.h"

#include <vcmi/spells/Magic.h>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
class CSpell;
namespace battle { class Unit; }
namespace spells { class Caster; }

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

/// The same for damage a cast left behind and that lands later, with no cast
/// of its own: a tick, a linked share, a delayed judgment, a discharge. It is
/// a hero spell of its level when a hero's cast left it, and it carries only
/// what is stored on the target; the points the cast captured are not fed yet.
DLL_LINKAGE std::optional<MagicHitRecord> magicHitForDelayed(const CBattleInfoCallback & battle, const CSpell & spell,
	bool leftByHeroCast, const battle::Unit & target);
}

VCMI_LIB_NAMESPACE_END
