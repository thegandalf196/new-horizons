/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>
class CGHeroInstance;
class CBattleInfoCallback;
class CSpell;
struct WisdomCombatState;
class IBonusBearer;
struct Bonus;
namespace spells { class Caster; class Spell; }

/// What the items of a hero, and items that act on the whole battle, change about the hero's spells.
/// Rules that look back ("the first spell", "the second time") read the completed casts of the battle.
namespace itemSpellRules
{
/// Rating (entities/hero/HeroAttributeScale.h) of the hero's Spell Power for this spell: points for
/// its School are added first, and the shares of the battle are taken from the rating of the sum.
DLL_LINKAGE int32_t spellPowerRating(const CGHeroInstance & hero, const spells::Spell & spell, int32_t ownSpellPower);

/// Whether the item that strengthens the first spell of a battle still waits for it.
DLL_LINKAGE bool firstSpellWaits(const IBonusBearer & hero);
/// Points of Magic Resistance, in basis points, that this first spell ignores.
DLL_LINKAGE int32_t firstSpellPenetration(const IBonusBearer & hero);

/// Price after the percentages and points of items. Discounts round up, as every other one, and leave at least one point.
DLL_LINKAGE int32_t reducedCost(const CGHeroInstance & hero, const spells::Spell & spell, int32_t cost);
/// Points that an item of the other hero adds to this spell.
DLL_LINKAGE int32_t addedByEnemy(const CGHeroInstance & enemy, int32_t spellLevel);
/// What an item of the other hero adds to the price of the first spell of the battle.
DLL_LINKAGE int32_t addedToFirstSpell(const CGHeroInstance & enemy, const WisdomCombatState & casts, int32_t cost);
/// Points by which the first spell of the battle is cheaper or dearer.
DLL_LINKAGE int32_t firstSpellCost(const CGHeroInstance & hero, const WisdomCombatState & casts);
/// The first spell of a School, or the first repeated spell, costs nothing in a battle.
DLL_LINKAGE bool castIsFree(const CGHeroInstance & hero, const spells::Spell & spell, const WisdomCombatState & casts);

/// Rounds for the first helpful or harmful spell of the battle that lasts a number of rounds.
DLL_LINKAGE int32_t firstTimedSpellRounds(const CGHeroInstance & hero, const CSpell & spell, const CBattleInfoCallback & battle);

/// Damage of a hero's spell after the protection that the target has against spells of its level.
DLL_LINKAGE int64_t receivedDamage(const spells::Caster * caster, const CSpell & spell, const IBonusBearer & target, int64_t damage);

/// What items of the recipient take from a harmful effect that lands: rounds and lost Speed. True when the effect changed.
DLL_LINKAGE bool softenHarm(const IBonusBearer & recipient, Bonus & effect);
/// Whether the protection against the first harmful spell of the battle still waits.
DLL_LINKAGE bool firstHostileSpellWaits(const IBonusBearer & unit);
/// The marker that ends this protection for the rest of the battle.
DLL_LINKAGE Bonus firstHostileSpellSpent();

/// Spells of this level and higher can be cast only once in the battle; 0 when no item says so.
DLL_LINKAGE int32_t onceInBattleFromLevel(const CGHeroInstance & hero);
/// Whether such a rule forbids this spell now.
DLL_LINKAGE bool castAlready(const CGHeroInstance & hero, const spells::Spell & spell, const CBattleInfoCallback & battle);
}
