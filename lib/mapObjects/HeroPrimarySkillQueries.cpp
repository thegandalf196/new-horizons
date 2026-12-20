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
#include "../entities/hero/NewHorizonsStrongholdSpecialties.h"
#include <algorithm>
#include <limits>

namespace
{
template<typename PhysicalSkill>
int withHeroBonuses(const CGHeroInstance & hero, PrimarySkill id, int ordinary, const PhysicalSkill & getPhysical)
{
	const int sage = id == PrimarySkill::KNOWLEDGE
		&& hero.hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.sage") ? 50 : 0;
	int specialty = 0;
	if((id == PrimarySkill::SPELL_POWER || id == PrimarySkill::KNOWLEDGE) && hero.getHeroTypeID().hasValue() && hero.compiledDevelopment())
	{
		const auto * rules = newHorizonsHeroes::strongholdRules(&hero, "core:terek");
		if(rules && rules->strongman && rules->strongman->primaryPointsPerBonus > 0)
		{
			const auto physicalSkill = id == PrimarySkill::SPELL_POWER ? PrimarySkill::ATTACK : PrimarySkill::DEFENSE;
			specialty = std::max(0, getPhysical(physicalSkill)) / rules->strongman->primaryPointsPerBonus;
		}
	}
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(), static_cast<int64_t>(ordinary) + sage + specialty));
}
}

int CGHeroInstance::getProjectedPrimSkillLevel(PrimarySkill id, const BonusList & primary) const
{
	// This perk contributes a value-mode modifier. Feed it through the same stacking and cap as ordinary Spell Power.
	const auto * input = &primary;
	std::optional<BonusList> augmented;
	if(id == PrimarySkill::SPELL_POWER && usesPrimaryGrowth() && newHorizonsElementalAttunement::perfectConvergence(this))
	{
		augmented.emplace(primary);
		augmented->push_back(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL,
			BonusSource::SECONDARY_SKILL, 25, BonusSourceID(SecondarySkill(SecondarySkill::decode(newHorizonsElementalAttunement::SKILL_ID))),
			BonusSubtypeID(id), BonusValueType::PERCENT_TO_ALL));
		input = &*augmented;
	}
	const auto projected = [&](PrimarySkill skill)
	{
		return primarySkillPolicy::projectedValue(skill, *input, usesPrimaryGrowth() ? &getPrimaryGrowthRules() : nullptr);
	};
	return withHeroBonuses(*this, id, projected(id), projected);
}

int CGHeroInstance::getPrimSkillLevel(PrimarySkill id) const
{
	if(id == PrimarySkill::SPELL_POWER && usesPrimaryGrowth() && newHorizonsElementalAttunement::perfectConvergence(this))
		return getProjectedPrimSkillLevel(id, *getAllBonuses(Selector::type()(BonusType::PRIMARY_SKILL)));

	const int effective = valOfBonuses(BonusType::PRIMARY_SKILL, BonusSubtypeID(id));
	const int ordinary = usesPrimaryGrowth()
		? primarySkillPolicy::growthValue(effective, primaryGrowthRules)
		: primarySkills.getSkill(id).load();
	return withHeroBonuses(*this, id, ordinary, [this](PrimarySkill skill){ return getPrimSkillLevel(skill); });
}
