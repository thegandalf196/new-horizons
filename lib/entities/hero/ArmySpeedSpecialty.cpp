/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "ArmySpeedSpecialty.h"

#include "CHero.h"
#include "NewHorizonsHeroRules.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/BonusSelector.h"
#include "../../bonuses/Updaters.h"
#include "../../mapObjects/CGHeroInstance.h"

namespace newHorizonsHeroes
{
namespace
{
/// Creature specialties limit their Speed to one creature line; this one has no limiter.
bool isWholeArmySpeed(const Bonus & bonus)
{
	return bonus.type == BonusType::STACKS_SPEED && bonus.source == BonusSource::HERO_SPECIAL && !bonus.limiter;
}

bool growsWithLevel(const Bonus & bonus)
{
	return std::dynamic_pointer_cast<const TimesHeroLevelUpdater>(bonus.updater) != nullptr;
}

bool hasGrowingArmySpeed(const CHero & hero)
{
	return std::ranges::any_of(hero.specialty, [](const auto & bonus)
		{ return isWholeArmySpeed(*bonus) && growsWithLevel(*bonus); });
}
}

void describeArmySpeed(const CHero & hero, const CGHeroInstance * capturedHero, SpecialtyPresentation & result)
{
	if(!capturedHero || !hasGrowingArmySpeed(hero))
		return;
	const int speed = capturedHero->valOfBonuses(Selector::type()(BonusType::STACKS_SPEED)
		.And(Selector::source(BonusSource::HERO_SPECIAL, BonusSourceID(hero.getId()))));
	result.description += " Currently +" + std::to_string(speed) + ".";
}

void renewArmySpeed(CGHeroInstance & hero)
{
	const auto * type = hero.getHeroType();
	if(!type || !hasGrowingArmySpeed(*type))
		return;
	const auto & present = hero.getExportedBonusList();
	if(std::ranges::any_of(present, [](const auto & bonus) { return isWholeArmySpeed(*bonus) && growsWithLevel(*bonus); }))
		return;
	hero.removeBonuses(CSelector([](const Bonus * bonus) { return isWholeArmySpeed(*bonus); }));
	for(const auto & bonus : type->specialty)
		if(isWholeArmySpeed(*bonus))
			hero.addNewBonus(bonus);
	hero.gender = type->gender;
}
}
