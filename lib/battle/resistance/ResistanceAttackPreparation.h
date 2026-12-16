/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
struct BattleAttackInfo;
struct DamagePayloadPreparation;
namespace battle { class Unit; }

namespace resistance
{
struct AttackFacts;

/// A transferred share already passed through Resistance on the primary target.
/// Only the recipient's immunity to magical damage or to all magic can reduce it.
DLL_LINKAGE int64_t magicShotShareDamage(const battle::Unit & target, int64_t share);

/// Fills the payload's resistance::AttackFacts in a battle whose captured rules
/// use Resistance, and does nothing in any other battle. Called once, after the
/// Orders of the payload are prepared, while the attack and both heroes are
/// still at hand.
DLL_LINKAGE void prepareAttackFacts(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	DamagePayloadPreparation & preparation);

/// The Magic Resistance a magical creature attack meets, with its named
/// sources: what prepareAttackFacts resolves for the calculator. Empty for a
/// physical attack and in a battle without the Resistance rules.
DLL_LINKAGE std::optional<Breakdown> forMagicalAttack(const CBattleInfoCallback & battle, const BattleAttackInfo & attack);

/// The older "intrinsic" protection of the defender in percent, as payload
/// finalisation always summed it: Graveplate, Stone Sentinel, Evasive Flight
/// and Bedrock. Under the Resistance rules the four parts are also recorded one
/// by one, so that no environment query runs twice for one attack.
DLL_LINKAGE double intrinsicProtectionPercent(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	AttackFacts & facts);

/// What finalisation still has to add under the Resistance rules: Hardened on
/// the defender and the Dauntless Assault of a praying stack. Does nothing in a
/// battle without them.
DLL_LINKAGE void finishAttackFacts(const BattleAttackInfo & attack, AttackFacts & facts);

/// Sylvan ranged cover by name: Covering Fire 15, Dappled Cover 20 / 25 of the
/// older rules become 15 / 20. Called by the Sylvan finalisation with each
/// cover it applies; records nothing unless the facts are prepared.
DLL_LINKAGE void recordRangedCover(AttackFacts & facts, bool coveringFire, int olderPercent);
/// The Ranged Resistance of one Sylvan cover: Covering Fire 15; Dappled Cover 20 for
/// its stronger variant (older 25), 15 otherwise; 0 without cover.
DLL_LINKAGE int32_t rangedCoverBasisPoints(bool coveringFire, int olderPercent);
}

VCMI_LIB_NAMESPACE_END
