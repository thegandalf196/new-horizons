/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameRandomizer.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/CHeroClass.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../entities/hero/NewHorizonsPrimaryGrowth.h"
#include <vstd/RNG.h>

std::array<int, GameConstants::PRIMARY_SKILLS> newHorizonsHeroes::levelAttributeChances(const CGHeroInstance & hero)
{
	std::array<int, GameConstants::PRIMARY_SKILLS> chances{};
	bool drawn = true;
	if(hero.usesPrimaryGrowth())
	{
		const auto view = hero.getPrimaryGrowthView();
		if(!view)
			return chances;
		chances = view->profile.growth;
		drawn = view->profile.progressionVersion == PRIMARY_PROFILE_VERSION_ROLLED_POINT;
	}
	else
	{
		const auto * heroClass = hero.getHeroClass();
		const auto & classChances = hero.level < GameConstants::HERO_HIGH_LEVEL
			? heroClass->primarySkillLowLevel : heroClass->primarySkillHighLevel;
		for(size_t i = 0; i < chances.size(); ++i)
			chances[i] = classChances.at(i);
	}
	// Yog can only receive Attack or Defence on level-up
	if(drawn && hero.isCampaignYog())
		chances[PrimarySkill::SPELL_POWER] = chances[PrimarySkill::KNOWLEDGE] = 0;
	return chances;
}

void newHorizonsHeroes::resetPrimarySkillsToLevel(CGHeroInstance & hero, IGameRandomizer & gameRandomizer)
{
	const auto view = hero.getPrimaryGrowthView();
	for(const auto skill : PrimarySkill::ALL_SKILLS())
		hero.setPrimarySkill(skill, view ? view->profile.baseAtLevel(1)[skill.getNum()]
			: hero.getHeroClass()->primarySkillInitial[skill.getNum()], ChangeValueMode::ABSOLUTE);
	if(!view)
		return;

	const auto reached = hero.level;
	for(hero.level = 1; hero.level < reached; ++hero.level)
	{
		const auto gains = gameRandomizer.rollPrimarySkillsForLevelup(&hero);
		for(const auto skill : PrimarySkill::ALL_SKILLS())
			if(gains[skill.getNum()])
				hero.setPrimarySkill(skill, gains[skill.getNum()], ChangeValueMode::RELATIVE);
	}
}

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

	auto gains = newHorizonsHeroes::levelAttributeChances(*hero);
	if(view->profile.progressionVersion == newHorizonsHeroes::PRIMARY_PROFILE_VERSION_ROLLED_POINT)
		gains = newHorizonsHeroes::rolledPrimaryPoint(gains,
			heroLevelSeed(heroLevelDraws::Kind::ATTRIBUTES, hero, static_cast<int32_t>(hero->level) + 1));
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
	const auto chances = newHorizonsHeroes::levelAttributeChances(*hero);
	return static_cast<PrimarySkill>(RandomGeneratorUtil::nextItemWeighted(chances, heroStream(hero).seed));
}
