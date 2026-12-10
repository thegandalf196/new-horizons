/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownSpecializationValuation.h"
#include "AdventureSpecialtyRewards.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/ResourceSet.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/callback/IGameInfoCallback.h"
#include "../../../lib/entities/hero/NewHorizonsRampartSpecialties.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapObjects/GovernorFactionPrograms.h"
#include "../../../lib/mapObjects/GovernorFoundry.h"
#include "../../../lib/mapObjects/TownSpecialization.h"

namespace NK2AI
{
int32_t townSpecializationDailyGoldValue(const CGTownInstance & town)
{
	const auto specialty = newHorizonsTowns::specialization(town);
	if(!specialty)
		return 0;

	switch(specialty->effect)
	{
	case newHorizonsTowns::SpecializationEffect::RESOURCES:
		if(specialty->dailyResource > 0)
		{
			if(specialty->resource == GameResID::GOLD)
				return 0; // Already included in town.dailyIncome()[EGameResID::GOLD].
			TResources daily;
			daily[specialty->resource] = specialty->dailyResource;
			const int32_t fullValue = daily.marketValue();
			return specialty->activeDailyResource() > 0 ? fullValue : fullValue / 2;
		}
		if(specialty->weeklyResource > 0 && specialty->resource.hasValue())
		{
			TResources weekly;
			weekly[specialty->resource] = specialty->weeklyResource;
			return weekly.marketValue() / 7;
		}
		return 0;
	case newHorizonsTowns::SpecializationEffect::CREATURE_GROWTH:
		if(const auto * creature = specialty->creature.toCreature())
			return std::max<int32_t>(1, creature->getFullRecruitCost()[EGameResID::GOLD]) * specialty->weeklyGrowth / 7;
		return 0;
	case newHorizonsTowns::SpecializationEffect::GOVERNOR_EXPERIENCE:
		return specialty->inactiveWithoutGovernors ? 0 : 150;
	case newHorizonsTowns::SpecializationEffect::MARKETPLACE_COUNT:
		return town.hasBuiltResourceMarketplace() ? 150 : 0;
	case newHorizonsTowns::SpecializationEffect::THIEVES_GUILD_COUNT:
		return town.hasBuilt(BuildingID::TAVERN) ? 100 : 0;
	case newHorizonsTowns::SpecializationEffect::HERO_HIRE_DISCOUNT:
		return town.hasBuilt(BuildingID::TAVERN) ? 75 : 0;
	case newHorizonsTowns::SpecializationEffect::CONSTRUCTION_DISCOUNT:
	case newHorizonsTowns::SpecializationEffect::RECRUIT_DISCOUNT:
	case newHorizonsTowns::SpecializationEffect::VISIT_MOVEMENT:
	case newHorizonsTowns::SpecializationEffect::WEEKLY_VISIT_EXPERIENCE:
		return 150;
	case newHorizonsTowns::SpecializationEffect::MACHINE_PRICE:
		return town.hasBuilt(BuildingID::BLACKSMITH) ? 100 : 0;
	case newHorizonsTowns::SpecializationEffect::NONE:
		return 0;
	}
	return 0;
}

int32_t townSpecializationVisitGoldValue(const CGTownInstance & town, const CGHeroInstance & hero)
{
	if(!town.getOwner().isValidPlayer() || town.getOwner() != hero.getOwner())
		return 0;
	const auto specialty = newHorizonsTowns::specialization(town);
	if(!specialty)
		return 0;

	if(specialty->weeklyVisitExperience > 0 && hero.getVisitedTown() != &town && town.cb)
	{
		const int32_t currentWeek = newHorizonsGovernors::foundryWeek(town.cb->getCalendar());
		if(town.getSpecializationVisitLastWeek() != currentWeek)
			return static_cast<int32_t>(std::min<TExpType>(3000, hero.calculateXp(specialty->weeklyVisitExperience)));
	}
	if(specialty->visitMovementPercent > 0)
	{
		const auto & stacking = newHorizonsGovernors::stablesMovementStacking();
		const auto existing = hero.getBonuses([&](const Bonus * bonus)
		{
			return bonus->type == BonusType::MOVEMENT
				&& bonus->subtype == BonusSubtypeID(BonusCustomSubtype::heroMovementLand)
				&& bonus->valType == BonusValueType::PERCENT_TO_BASE
				&& bonus->duration == BonusDuration::ONE_WEEK
				&& bonus->stacking == stacking
				&& bonus->val >= specialty->visitMovementPercent;
		});
		if(existing->empty())
			return 450;
	}
	return 0;
}

int32_t townSpecializationExtraReward(const CGTownInstance & town, const CGHeroInstance & hero,
	PlayerRelations relations, int dailyIncomeMultiplier)
{
	int32_t extra = getResourcesGoldReward(newHorizonsHeroes::patronessOnNextEntry(hero, town));
	if(relations == PlayerRelations::SAME_PLAYER)
		extra += townSpecializationVisitGoldValue(town, hero);
	else
		extra += dailyIncomeMultiplier * townSpecializationDailyGoldValue(town);
	return extra;
}
}
