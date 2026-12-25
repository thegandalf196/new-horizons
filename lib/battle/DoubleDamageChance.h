/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

namespace battle
{
class Unit;

/// Percent chance that this attack of the unit deals double damage. A source may be limited to
/// melee or to ranged attacks by its effect range.
DLL_LINKAGE int doubleDamageChance(const Unit & attacker, bool ranged);
}
