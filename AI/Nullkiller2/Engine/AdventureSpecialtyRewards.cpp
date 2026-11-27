/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AdventureSpecialtyRewards.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/entities/ResourceTypeHandler.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/hero/NewHorizonsAcademySpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsDungeonAdventureSpecialties.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGResource.h"
#include "../../../lib/mapObjects/NewHorizonsEstatesPolicy.h"
#include "../../../lib/rewardable/Interface.h"
#include <limits>
namespace NK2AI
{
int32_t getResourcesGoldReward(const TResources & resources)
{
	int64_t result = 0;
	for(const auto resource : LIBRARY->resourceTypeHandler->getAllObjects())
		if(resources[resource] > 0)
			result += resource == EGameResID::GOLD ? resources[resource] : int64_t{resources[resource]} * 100;
	return static_cast<int32_t>(std::min<int64_t>(result, std::numeric_limits<int32_t>::max()));
}

int32_t spoilsOfAlchemyReward(const CGHeroInstance * hero, const CGObjectInstance * target)
{
	const auto * army = dynamic_cast<const CCreatureSet *>(target);
	if(!hero || !army || newHorizonsHeroes::spoilsGoldPerMercury(hero) <= 0)
		return 0;
	TResources mercury;
	mercury[EGameResID::MERCURY] = newHorizonsHeroes::spoilsOfAlchemyMercury(hero, newHorizonsHeroes::spoilsRecruitmentGold(*army));
	return getResourcesGoldReward(mercury);
}

int32_t resourcePileSpecialtyReward(const CGResource & resource, const CGHeroInstance * hero)
{
	if(!hero || !hero->getHeroType())
		return 0;
	const auto identity = hero->getHeroType()->getJsonKey();
	if(identity != "core:calid" && identity != "core:grindan")
		return 0;
	const auto original = resource.getVisitResources(nullptr);
	const auto ordinary = newHorizonsEstates::visitReward(original, hero);
	return getResourcesGoldReward(resource.getVisitResources(hero) - ordinary);
}

int32_t waterWheelSpecialtyReward(const CGObjectInstance & object, const CGHeroInstance * hero)
{
	const auto * rules = newHorizonsHeroes::dungeonRules(hero, "core:damacon");
	const auto * rewardable = dynamic_cast<const Rewardable::Interface *>(&object);
	if(!rules || !rules->goldSniffer || !rewardable)
		return 0;
	const auto available = rewardable->getAvailableRewards(hero, Rewardable::EEventType::EVENT_FIRST_VISIT);
	int64_t result = 0;
	for(const auto index : available)
	{
		const auto bonus = getResourcesGoldReward(newHorizonsHeroes::goldSnifferBonus(
			rewardable->configuration.info.at(index).reward.resources, hero, object.ID));
		if(rewardable->configuration.selectMode == Rewardable::SELECT_PLAYER)
			result = std::max<int64_t>(result, bonus);
		else
			result += bonus;
		if(rewardable->configuration.selectMode == Rewardable::SELECT_FIRST)
			break;
	}
	// Native SELECT_RANDOM draws uniformly from matching rewards; appearance
	// chances have already filtered configuration.info during object generation.
	if(rewardable->configuration.selectMode == Rewardable::SELECT_RANDOM && !available.empty())
		result /= available.size();
	return static_cast<int32_t>(std::min<int64_t>(result, std::numeric_limits<int32_t>::max() - 1000));
}
}
