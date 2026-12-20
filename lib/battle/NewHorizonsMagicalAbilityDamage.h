/*
 * NewHorizonsMagicalAbilityDamage.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../Global.h"

#include <cstdint>
#include <optional>

class CBattleInfoCallback;

namespace battle
{
class Unit;
}

namespace newHorizonsMagicalAbilityDamage
{
/// Narrow engine damage basis, evaluated lazily against CURRENT owned state.
/// The engine adapter admits the exact synchronized unit/context and retains its
/// private rules/Order/controller owners. No native callback or Hero state escapes.
/// Unsupported, foreign or stale domains throw; missing facts are never zero.
class DLL_LINKAGE FireDamageContext
{
public:
	virtual ~FireDamageContext() = default;
	virtual bool usesMultiplicativeMDR() const = 0;
	virtual int holdTheLineReductionBasisPoints(const battle::Unit & target) const = 0;
	virtual int perkReductionBasisPoints(const battle::Unit & target) const = 0;
	/// The Magic Resistance the Fire meets under the Resistance rules, which then
	/// replaces the reductions above; empty in a battle without those rules.
	virtual std::optional<int32_t> magicResistanceBasisPoints(const battle::Unit & target) const = 0;
};
/// Same canonical Fire pipeline; neither unit nor context is retained by this call.
DLL_LINKAGE int64_t adjustFireDamage(const FireDamageContext & context,
	const battle::Unit & target, int64_t rawDamage);
/// Applies saved New Horizons magical damage reduction to non-spell ability damage.
/// Spell resistance, spell-specific modifiers, and caster bonuses are intentionally excluded.
/// Native Fire immunity for nonspell effects. ANY school immunity is not a Fire source.
DLL_LINKAGE bool fireImmune(const battle::Unit & target);
/// Target-only Fire damage in a captured multiplicative-MDR context; unsupported positive damage throws.
/// One union of Fire/ANY reductions, no cast or caster bonus. Owner admission must validate dependency.
DLL_LINKAGE int64_t adjustFireDamage(const CBattleInfoCallback & battle, const battle::Unit & target, int64_t rawDamage);
DLL_LINKAGE int64_t adjustDamage(const CBattleInfoCallback & battle, const battle::Unit & target, int64_t rawDamage);
/// Ability damage that only the target's own reduction answers, in every older
/// battle. Under the Resistance rules there is one Magic Resistance and it applies.
DLL_LINKAGE int64_t adjustIntrinsicOnlyDamage(const CBattleInfoCallback & battle, const battle::Unit & target, int64_t rawDamage);
}
