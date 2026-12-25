/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CBattleInfoCallback;
class CGameHandler;

/// Items of the heroes that act when a round begins.
namespace itemRoundEffects
{
void beginRound(CGameHandler & handler, const CBattleInfoCallback & battle, bool firstRound);
}
