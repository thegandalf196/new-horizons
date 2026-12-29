/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroAttributeScale.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../spells/NewHorizonsMagic.h"
#include <algorithm>
#include <limits>

namespace
{
int scaled(const CGHeroInstance & hero, int points, int factor)
{
	if(!hero.usesPrimaryGrowth())
		return points;
	return static_cast<int>(std::clamp<int64_t>(int64_t{points} * factor,
		std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}
}

namespace heroAttributes
{
int rating(const CGHeroInstance & hero, int points)
{
	return scaled(hero, points, RATING_PER_POINT);
}

int knowledgeMana(const CGHeroInstance & hero, int knowledge)
{
	return scaled(hero, knowledge, newHorizonsMagic::spellPointsManaPerKnowledge(hero.getMagicRules()));
}

int rating(const CGHeroInstance & hero, PrimarySkill attribute)
{
	return rating(hero, hero.getPrimSkillLevel(attribute));
}
}
