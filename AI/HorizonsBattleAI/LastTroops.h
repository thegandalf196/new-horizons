/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/Destination.h"

class CPlayerBattleCallback;
namespace spells { class Mechanics; }

namespace horizonsCombat
{
/// True when the damage of the cast leaves its own side no creature. Such a cast never wins: at best nobody is left.
bool killsLastTroops(const CPlayerBattleCallback & battle, const spells::Mechanics & mechanics, const battle::Target & aim);
}
