/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <functional>
class CGameHandler;
class CBattleInfoCallback;
class CGHeroInstance;
class CSpell;
class CStack;
namespace battle { class Unit; }

/// Server side of the War Machines Ballista spell perks (see lib NewHorizonsBallistaPerks.h).
namespace battleBallistaPerks
{
/// The Ballista's first hit of the round: Mana Bolts restores Mana and Spell Conduit
/// arms the cost reduction of the hero's next spell this round.
void onBallistaHit(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit * ballista);
/// After a hero spell: a paid cast spends a pending Spell Conduit reduction, and a
/// single-target damage spell on a surviving enemy stack triggers Arcane Volley once per round.
using FireBolt = std::function<void(const CStack * ballista, const CStack * target)>;
void afterHeroSpell(CGameHandler & handler, const CBattleInfoCallback & battle, const CGHeroInstance & hero,
	const CSpell & spell, const battle::Unit * singleTarget, const FireBolt & fire);
}
