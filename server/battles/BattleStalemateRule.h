/*
 * BattleStalemateRule.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include "../../lib/constants/Enumerations.h"

#include <optional>

class CBattleInfoCallback;
class CGameHandler;

/// Authority side of the battle round limit (lib/battle/BattleStalemate.h).
namespace battleStalemateRule
{
/// Opens the stalemate window as the first round begins.
void begin(CGameHandler & handler, const CBattleInfoCallback & battle);
/// Counts one completed full round and warns both sides from the warning threshold. At the
/// limit it returns the result that ends the battle with the attacker forced to retreat; the
/// defender is the victor.
std::optional<EBattleResult> afterFullRound(CGameHandler & handler, const CBattleInfoCallback & battle);
}
