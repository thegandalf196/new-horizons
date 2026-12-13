/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/networkPacks/PacksForClientBattle.h"

namespace battle { class Unit; }

namespace battleStunFeedback
{
/// Capture the recipient's name before an accepted action can retire its owner.
BattleLogMessage forfeitureMessage(const BattleID & battleId, const battle::Unit & unit);
}
