/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <vector>
class CGameHandler;
class CBattleInfoCallback;
class CStack;
struct BattleStackAttacked;
/// Server authority for Elemental Tides: round bundles, Swell and on-hit effects.
namespace battleElementalTides
{
/// Before BattleNextRound: Swell's unused temporary HP expires with its round.
void endRound(CGameHandler & game, const CBattleInfoCallback & battle);
/// After BattleNextRound: grant this round's tide bonuses and Swell.
void beginRound(CGameHandler & game, const CBattleInfoCallback & battle);
/// A unit that arrived after the round began joins the tide before it acts.
void onActivation(CGameHandler & game, const CBattleInfoCallback & battle, const CStack & stack);
/// Water slow and Ember Wake on damaged enemies, and Riptide on a melee attacker.
void afterAttack(CGameHandler & game, const CBattleInfoCallback & battle, const CStack * attacker,
	const CStack * defender, const std::vector<BattleStackAttacked> & hits, bool melee, bool counter);
}
