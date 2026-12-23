/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleAction.h"

#include <utility>
#include <vector>

class CPlayerBattleCallback;
class CStack;

namespace horizonsCombat
{
class RoundOutlook;

/// Every Order the hero may issue now, with the army value it is expected to win this round.
/// stackAction is what the active stack will do right after it.
std::vector<std::pair<BattleAction, double>> orderForecasts(const CPlayerBattleCallback & battle, const CStack & actor,
	const RoundOutlook & outlook, const BattleAction & stackAction);
}
