/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../bonuses/Bonus.h"

class CGHeroInstance;
class IBonusBearer;

/// The assembled Homeland Regalia: the Skill of the hero's own town gains a little less than one rank,
/// and one effect of its own. Every number of the nine Skills is here; each Skill asks at one place of its own.
namespace homelandRegalia
{
/// Consecrated Arms: Faith for the strength of prayers, and rounds of the first prayer of a battle.
inline constexpr int PRAYER_FAITH = 48;
inline constexpr int FIRST_PRAYER_ROUNDS = 1;
/// Sylvan Tactics: damage of ambush strikes, percent, and places to hide in the first round.
inline constexpr int AMBUSH_DAMAGE_PERCENT = 16;
inline constexpr int FIRST_ROUND_HIDING_PLACES = 1;
/// Metamagic: Spell Power of each second spell, and double casts in a battle.
inline constexpr int SECOND_SPELL_POWER = 12;
inline constexpr int DOUBLE_CASTS = 1;
/// Shroud of Nighon: damage of flanking attacks, percent, and Resistance of the attacker after one, basis points.
inline constexpr int FLANKING_DAMAGE_PERCENT = 16;
inline constexpr int FLANKING_RESISTANCE = 500;
/// Demonic Gating: share of the stack that a Gate brings, points, and Initiative of the gated creatures.
inline constexpr int GATE_POINTS = 8;
inline constexpr int GATED_INITIATIVE = 1;
/// Necromancy: share of the fallen that rises, points. One in so many raised creatures is a Wight.
inline constexpr int RAISING_POINTS = 8;
inline constexpr int RAISED_FOR_ONE_WIGHT = 10;
/// Bloodrage: the ceiling, percent, and steps at the start of a battle.
inline constexpr int BLOODRAGE_CEILING = 12;
inline constexpr int BLOODRAGE_STEPS = 1;
/// Handling of Hazardous Beasts: strength of the abilities, percent, and share of the fallen that returns.
inline constexpr int BEAST_STRENGTH_PERCENT = 20;
inline constexpr int BEASTS_RETURN_PERCENT = 5;
/// Elemental Tides: Fire and Air, Water, both percent, and Earth, basis points.
inline constexpr int TIDE_PERCENT = 12;
inline constexpr int WATER_TIDE_PERCENT = 4;
inline constexpr int EARTH_TIDE_REDUCTION = 800;

/// Whether the hero, or a creature of the hero's army, has the Regalia.
DLL_LINKAGE bool worn(const IBonusBearer & bearer);
DLL_LINKAGE bool worn(const CGHeroInstance * hero);

/// The Skill of the hero that only one town teaches; empty for a hero without one.
DLL_LINKAGE std::string skillOfTown(const CGHeroInstance & hero);
/// Text of what the Regalia does for that Skill; empty without one.
DLL_LINKAGE std::string effectTextID(const CGHeroInstance & hero);

DLL_LINKAGE bool firstPrayerWaits(const CGHeroInstance & hero);
/// The marker that ends the longer first prayer for the rest of the battle.
DLL_LINKAGE Bonus firstPrayerSpent();
/// The Resistance of a stack after its flanking attack, until its next turn.
DLL_LINKAGE std::vector<Bonus> flankingResistance();
}
