/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleAction.h"

class CPlayerBattleCallback;
class CStack;

namespace horizonsCombat
{
/// The best Order for a prompt that accepts nothing else, skipping the Orders the server refused.
std::optional<BattleAction> orderExcept(const CPlayerBattleCallback & battle, const CStack & actor,
	const std::set<HeroCommand> & refusedOrders);
}
