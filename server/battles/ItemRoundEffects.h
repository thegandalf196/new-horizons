/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CBattleInfoCallback;
class CGameHandler;
class CGHeroInstance;
class CSpell;
namespace battle { class Unit; }

/// Items of the heroes that act when a round begins.
namespace itemRoundEffects
{
void beginRound(CGameHandler & handler, const CBattleInfoCallback & battle, bool firstRound);
/// Resistance of the Homeland Regalia for a stack that has made a flanking attack.
void guardAfterFlanking(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & attacker);
/// After a spell with an element: until the next one, spells of the other elements are stronger.
void rememberElement(CGameHandler & handler, const CGHeroInstance & hero, const CSpell & spell);
}
