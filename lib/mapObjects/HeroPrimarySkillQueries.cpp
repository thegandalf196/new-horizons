/*
 * HeroPrimarySkillQueries.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "CGHeroInstance.h"
#include "../bonuses/PrimarySkillPolicy.h"
#include "../bonuses/BonusList.h"
#include "../battle/NewHorizonsElementalAttunement.h"
#include "../entities/hero/PrimaryByLevel.h"
#include <algorithm>
#include <limits>

namespace
{
constexpr int SAGE_KNOWLEDGE = 2;
constexpr int PERFECT_CONVERGENCE_PERCENT = 25;

/// Adds what the hero's perks and specialty give on top of the points and their bonuses.
int withHeroBonuses(const CGHeroInstance & hero, PrimarySkill id, int ordinary)
{
	int64_t result = ordinary;
	if(id == PrimarySkill::SPELL_POWER && hero.usesPrimaryGrowth() && newHorizonsElementalAttunement::perfectConvergence(&hero))
		result += (int64_t{ordinary} * PERFECT_CONVERGENCE_PERCENT + 50) / 100;
	if(id == PrimarySkill::KNOWLEDGE && hero.hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.sage"))
		result += SAGE_KNOWLEDGE;
	if(const auto * steps = newHorizonsHeroes::primaryByLevel(hero))
		result += steps->at(static_cast<int>(hero.level))[id.getNum()];
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(), result));
}
}

int CGHeroInstance::getProjectedPrimSkillLevel(PrimarySkill id, const BonusList & primary) const
{
	return withHeroBonuses(*this, id,
		primarySkillPolicy::projectedValue(id, primary, usesPrimaryGrowth() ? &getPrimaryGrowthRules() : nullptr));
}

int CGHeroInstance::getPrimSkillLevel(PrimarySkill id) const
{
	const int effective = valOfBonuses(BonusType::PRIMARY_SKILL, BonusSubtypeID(id));
	return withHeroBonuses(*this, id, usesPrimaryGrowth()
		? primarySkillPolicy::growthValue(effective, primaryGrowthRules)
		: primarySkills.getSkill(id).load());
}
