/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CBattleInfoCallback;
class CGameHandler;
struct BattleAttack;
namespace battle { class Unit; }

/// Items of a hero that act on what has happened in the battle since the last action.
namespace itemFallenEnemies
{
/// Pays for enemy stacks that have fallen, and ends the wait for the hero's first spell.
void settle(CGameHandler & handler, const CBattleInfoCallback & battle);
/// What follows a melee attack: a sweep over a second enemy, and the dread of an execution.
void afterMelee(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & defender, const BattleAttack & attack);
}
