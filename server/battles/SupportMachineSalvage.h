/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CBattleInfoCallback;
class CGameHandler;

namespace supportMachineSalvage
{
/// Quartermaster Salvage Crew, resolved as an action ends: when the action destroyed a
/// hero's Cart or Tent and the other machine survived it, the survivor gains two hit
/// markers, both current and maximum. Once per battle: a side has only two machines,
/// and the granted bonus marks the survivor so a carried-over action ledger cannot repeat it.
void resolve(CGameHandler & handler, const CBattleInfoCallback & battle);
}
