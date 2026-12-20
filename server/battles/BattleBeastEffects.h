/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleUnitTurnReason.h"

VCMI_LIB_NAMESPACE_BEGIN
class CBattleInfoCallback;
class CStack;
VCMI_LIB_NAMESPACE_END
class CGameHandler;

/// What the Handling of Hazardous Beasts abilities do when a stack's activation starts.
namespace battleBeastEffects
{
/// Cannibalism: the Gnolls digest their feast, restoring Health and fallen Gnolls up to the
/// battle-start count; whatever does not fit is lost. Only a new activation (its turn or a
/// morale turn) counts, not a turn regained after a spell.
void onActivation(CGameHandler & handler, const CBattleInfoCallback & battle, const CStack & stack,
	BattleUnitTurnReason reason);
}
