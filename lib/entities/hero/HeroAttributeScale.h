/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../constants/EntityIdentifiers.h"

class CGHeroInstance;

/// How much a hero's Primary Attributes count for in the rules.
///
/// A rule with a number per attribute point ("12 damage per 10 Spell Power", "1 Mana per
/// Knowledge") asks for the attribute's rating here and never reads the attribute itself.
/// The scale the rules were written for is therefore set in this one place.
///
/// Points are what the hero has, gains, shows and compares with a map's conditions; those
/// read CGHeroInstance::getPrimSkillLevel. Attributes that something adds for one cast are
/// points too: add them up first and rate the sum once. Creatures have no rating. Their
/// Attack and Defense, and the spell power they cast with, use the same bonus type but not
/// this scale: a creature's spell power counts as a rating of its own, unmultiplied. CI/check_hero_attribute_reads.py lists every direct read and its reason.
namespace heroAttributes
{
/// Rating of one attribute point of a hero with New Horizons growth. Rules written in C++ use
/// the rating. A number in the data files is per point: divide it by this where it meets a
/// rating.
inline constexpr int RATING_PER_POINT = 20;
/// Steps of spell strength of one Spell Power point. A spell's power divided by its caster's
/// divisor is counted in these steps: a hero has two for each point, a creature one for each
/// point of its own spell power.
inline constexpr int POWER_STEPS_PER_POINT = 2;
/// Maximum Mana that a point of Knowledge gives such a hero, before Skills and perks.
inline constexpr int MANA_PER_KNOWLEDGE = 10;

/// Rating of so many points of any one attribute. A hero of the original rules has its
/// points as the rating, because those formulas are written for them.
DLL_LINKAGE int rating(const CGHeroInstance & hero, int points);
/// Rating of the hero's current attribute, with items and temporary bonuses.
DLL_LINKAGE int rating(const CGHeroInstance & hero, PrimarySkill attribute);
/// Maximum Mana from so many points of Knowledge; Mana has a scale of its own.
DLL_LINKAGE int knowledgeMana(const CGHeroInstance & hero, int knowledge);
}
