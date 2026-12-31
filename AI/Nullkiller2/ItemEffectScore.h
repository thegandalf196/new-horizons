/* ItemEffectScore.h, part of VCMI engine; GNU General Public License v2.0 or later */
#pragma once

struct Bonus;
class CGHeroInstance;

namespace NK2AI::itemEffectScore
{
/// Worth of an item effect that helps in battle, on the scale of getArtifactScoreForHero:
/// one point of Attack is worth 1000. Zero for effects that this list does not know.
int32_t worth(const Bonus & bonus);

/// Share of the hero's army, by strength, that the effect reaches. An effect of Defending counts as half.
double shareOfArmy(const CGHeroInstance & hero, const Bonus & bonus);

/// How far the effect serves this hero: an effect for one School only a hero who learned it,
/// any other effect as far as it reaches the army.
double reach(const CGHeroInstance & hero, const Bonus & bonus);
}
