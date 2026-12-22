/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CPlayerBattleCallback;

namespace horizons
{
/// Whether the hero leaves a battle its army can no longer win. The troops are lost either way, but a
/// hero that fled keeps its experience and artifacts and can be hired again.
bool fleesFrom(const CPlayerBattleCallback & battle, bool ownsTown);
/// The same from the fighting strength both sides have left.
DLL_LINKAGE bool hopeless(double own, double enemy, int level);
}
