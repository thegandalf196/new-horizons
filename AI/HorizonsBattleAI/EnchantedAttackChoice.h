/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleAction.h"

class CPlayerBattleCallback;
class CStack;

namespace horizonsCombat
{
/// The chosen attack, enchanted when what this adds is worth more than the Mana it costs.
BattleAction withEnchantment(const CPlayerBattleCallback & battle, const CStack & actor, BattleAction action);
}
