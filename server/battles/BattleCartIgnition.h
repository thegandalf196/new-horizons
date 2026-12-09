/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleUnitTurnReason.h"

class CGameHandler;
class BattleProcessor;
class CBattleInfoCallback;
class CStack;
namespace battle { class Unit; }

namespace newHorizonsCartEffects
{
/// Arms a pending Hellforge burning-hex ignition when the struck stack's next activation begins.
void beginIgnitionActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & unit, BattleUnitTurnReason reason);

/// Resolves an armed Hellforge burning-hex ignition when the stack completes its activation.
/// If the stack is still on the burning hex, deals Fire damage (PERIODIC context, 0 machine markers)
/// and clears the ignition; otherwise clears the ignition with no damage.
void completeIgnitionActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & unit, bool waiting);

/// Clears any armed Hellforge ignition left over at round end.
void expireIgnitionAtRoundEnd(CGameHandler & handler, const CBattleInfoCallback & battle);

/// After a Wood Elf / Grand Elf volley with a standing Enchanted Quiver: rolls once against
/// the surviving target; on success pushes up to 3 legal hexes away (NON_MAGICAL) and stuns.
void resolveForceArrow(CGameHandler & handler, BattleProcessor & processor,
	const CBattleInfoCallback & battle, const CStack * shooter, const CStack * target);
}
