/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CGameHandler;
class CBattleInfoCallback;

namespace battleRoundEntangle
{
/// Bonus ROUND_ENTANGLE: the hero's Entangle holds the fastest enemy stack that walks. It is no action of the
/// hero: it costs no Mana and does not count as a spell that the hero has cast.
void beginRound(CGameHandler & handler, const CBattleInfoCallback & battle);
}
