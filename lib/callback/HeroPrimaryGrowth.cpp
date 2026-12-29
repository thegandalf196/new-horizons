/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameRandomizer.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/CHeroClass.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../entities/hero/NewHorizonsPrimaryGrowth.h"
#include <vstd/RNG.h>

std::array<int, GameConstants::PRIMARY_SKILLS> GameRandomizer::rollPrimarySkillsForLevelup(const CGHeroInstance * hero)
{
	if(!hero->usesPrimaryGrowth())
	{
		std::array<int, GameConstants::PRIMARY_SKILLS> gains{};
		++gains[rollPrimarySkillForLevelup(hero).getNum()];
		return gains;
	}
	const auto view = hero->getPrimaryGrowthView();
	if(!view)
		return {};

	auto gains = view->profile.growth;
	if(view->profile.progressionVersion == newHorizonsHeroes::PRIMARY_PROFILE_VERSION_ROLLED_POINT)
	{
		// Yog can only receive Attack or Defence on level-up
		if(hero->isCampaignYog())
			gains[PrimarySkill::SPELL_POWER] = gains[PrimarySkill::KNOWLEDGE] = 0;
		gains = newHorizonsHeroes::rolledPrimaryPoint(gains,
			heroLevelSeed(heroLevelDraws::Kind::ATTRIBUTES, hero, static_cast<int32_t>(hero->level) + 1));
	}
	if(view->extraGrowth.empty())
		return gains;
	auto & generator = heroStream(hero).seed;
	std::vector<newHorizonsHeroes::ExtraPrimaryRoll> opportunities;
	std::vector<int> draws;
	for(const auto & chance : view->extraGrowth)
	{
		opportunities.push_back({chance.attribute, chance.chancePercent});
		draws.push_back(generator.nextInt(0, 99));
	}
	return newHorizonsHeroes::withExtraPrimaryGrowth(gains, opportunities, draws);
}

PrimarySkill GameRandomizer::rollPrimarySkillForLevelup(const CGHeroInstance * hero)
{
	const bool isLowLevelHero = hero->level < GameConstants::HERO_HIGH_LEVEL;
	const auto & skillChances = isLowLevelHero ? hero->getHeroClass()->primarySkillLowLevel : hero->getHeroClass()->primarySkillHighLevel;
	auto & heroRng = heroStream(hero);

	if(hero->isCampaignYog())
	{
		// Yog can only receive Attack or Defence on level-up
		std::vector<int> yogChances = {skillChances[0], skillChances[1]};
		return static_cast<PrimarySkill>(RandomGeneratorUtil::nextItemWeighted(yogChances, heroRng.seed));
	}
	return static_cast<PrimarySkill>(RandomGeneratorUtil::nextItemWeighted(skillChances, heroRng.seed));
}
