/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
struct BattleAttackInfo;
struct DamagePayloadPreparation;

namespace resistance
{
/// Fills the payload's resistance::AttackFacts in a battle whose captured rules
/// use Resistance, and does nothing in any other battle. Called once, after the
/// Orders of the payload are prepared, while the attack and both heroes are
/// still at hand.
DLL_LINKAGE void prepareAttackFacts(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	DamagePayloadPreparation & preparation);
}

VCMI_LIB_NAMESPACE_END
