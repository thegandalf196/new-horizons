/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace spells { class Mechanics; }

/// Conserved Formula under the Resistance rules. No cast is rejected whole any
/// more, so the Mana refund follows the Magic Resistance a single-target cast
/// met: floor(paid x Magic Resistance / refundDivisor). With the divisor of 200
/// a quarter of the cost returns at the cap of 50, nothing at 0.
namespace resistanceManaRefund
{
/// floor(paid x basisPoints / (100 x divisor)); nothing for a non-positive term.
DLL_LINKAGE int32_t share(int32_t paid, int32_t basisPoints, int32_t divisor);
/// The Magic Resistance in basis points the cast met on its one target: a
/// damaging spell the record's used value (nothing when grounded), any other
/// hostile magical spell the value its effects met after Precise Casting and
/// the Insistent floor. A friendly target or a beneficial spell met none.
DLL_LINKAGE int32_t metBasisPoints(const CBattleInfoCallback & battle, const spells::Mechanics & mechanics,
	const battle::Unit & target);
/// The refund the rules grant before the refund room bounds it.
DLL_LINKAGE int32_t refund(const CBattleInfoCallback & battle, const spells::Mechanics & mechanics,
	const battle::Unit & target, int32_t paid);
}
