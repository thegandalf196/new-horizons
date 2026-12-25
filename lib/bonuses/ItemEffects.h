/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

struct Bonus;
class CGHeroInstance;
class IBonusBearer;

namespace itemEffects
{
/// Everything one artifact does for a creature, one effect per line.
struct Entry
{
	ArtifactID artifact;
	std::string text;
};

/// Whether `onCreature` speaks for this bonus: it comes from an artifact and its type has a text.
DLL_LINKAGE bool covers(const Bonus & bonus);
/// The effects of artifacts on this creature, of its own hero or of the enemy, by artifact.
/// An effect that this creature cannot use, such as ranged damage without shots, is left out.
/// An effect that waits for the creature to Defend is listed with that condition.
DLL_LINKAGE std::vector<Entry> onCreature(const IBonusBearer & creature);

/// What the bonuses of an artifact that count a share of the hero's own attributes are worth for
/// this hero now, for example "-3 Attack". Empty for any other artifact.
DLL_LINKAGE std::string ownAttributeChange(const CGHeroInstance & hero, ArtifactID artifact);
}
