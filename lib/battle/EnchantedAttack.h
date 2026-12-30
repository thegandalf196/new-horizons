/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

VCMI_LIB_NAMESPACE_BEGIN

class BattleAction;
class CBattleInfoCallback;
class CGHeroInstance;
namespace battle
{
class Unit;
}

/// Bonus ENCHANTED_ATTACK: a creature of the hero may make its attack enchanted. The attack deals that much
/// more damage and the hero pays Mana by the level of the creature. The player chooses it for each attack
/// (BattleAction::enchantedAttack); no answer of the creature to an enemy is ever enchanted.
namespace enchantedAttack
{
/// Half the level of the creature, rounded up, from 1 to 4.
DLL_LINKAGE int manaCost(const battle::Unit & attacker);
/// The hero whose Mana would pay: the one the creature belongs to, while nobody else controls the creature.
/// Null when that hero has no such ability. War machines and towers are no creatures of the army.
DLL_LINKAGE const CGHeroInstance * payingHero(const CBattleInfoCallback & battle, const battle::Unit * attacker);
/// What an enchanted attack adds to the damage now; 0 when the unit cannot make one, too little Mana included.
DLL_LINKAGE int damagePercent(const CBattleInfoCallback & battle, const battle::Unit * attacker);
/// The action asks for no enchantment, or it is an attack that may be enchanted.
DLL_LINKAGE bool permits(const CBattleInfoCallback & battle, const BattleAction & action);
}

VCMI_LIB_NAMESPACE_END
