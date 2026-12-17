/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
class WalkedUnit;
}

/// The chances the server rolls once a blow has landed: spells cast after an attack and
/// Freezing Touch. A walk either strikes each of them or not; the forecast spans both.
namespace battle::engagement::afterHit
{
struct Roll
{
	enum class Kind : uint8_t { SPELL, FREEZING_TOUCH };
	Kind kind = Kind::SPELL;
	SpellID spell;
	int32_t level = 0;
	bool certain = false; ///< lands in every walk, rolled by none
};
/// The after-hit spells of each side's blows of one kind, read from the live units: the
/// attacker's first, then the defender's.
std::array<std::vector<AfterHitSpell>, 2> spells(const CBattleInfoCallback & battle, const Unit & attacker,
	const Unit & defender, bool ranged);
/// The rolls after `blow`, in the server's order. `frozenBeforeHit`: the victim was
/// Frozen before the blow, so Freezing Touch cannot refresh it.
std::vector<Roll> rolls(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow,
	const BattleAttackInfo & info, const CUnitState & actor, const CUnitState & victim, bool frozenBeforeHit);
/// Plays one roll that landed on `victim`, struck by `actor`.
void land(const CBattleInfoCallback & battle, const Roll & roll, const CUnitState & actor, WalkedUnit & victim);
/// What the forecast calls the roll.
std::string name(const Roll & roll);
/// Why an after-hit spell of either side cannot be followed; empty when every one can.
std::string unsupported(const CBattleInfoCallback & battle, const std::array<std::vector<AfterHitSpell>, 2> & spells,
	const Unit & attacker, const Unit & defender);
/// The most rolls a forecast spans; beyond them an attack is not described.
constexpr int MAX_ROLLS = 5;
/// Why the description's blows could make more rolls than a forecast spans; empty when they cannot.
std::string tooMany(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender);
/// The cause a forecast that met more rolls than it spans is refused with.
inline constexpr const char * TOO_MANY = "more chances after a hit than a forecast spans";
}
VCMI_LIB_NAMESPACE_END
