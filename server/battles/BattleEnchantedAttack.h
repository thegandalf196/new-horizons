/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

VCMI_LIB_NAMESPACE_BEGIN
class BattleAction;
class CBattleInfoCallback;
VCMI_LIB_NAMESPACE_END

class CGameHandler;

namespace battleEnchantedAttack
{
/// The attack that `action` asks for begins: the hero pays when it is an enchanted one.
/// Returns what the enchantment adds to the damage of its blows, 0 for a plain attack.
int pay(CGameHandler & game, const CBattleInfoCallback & battle, const BattleAction & action);
}
