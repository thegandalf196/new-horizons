/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../../lib/ResourceSet.h"
class CGHeroInstance;
class CGObjectInstance;
class CGResource;
namespace NK2AI
{
int32_t getResourcesGoldReward(const TResources & resources);
int32_t spoilsOfAlchemyReward(const CGHeroInstance * hero, const CGObjectInstance * target);
int32_t resourcePileSpecialtyReward(const CGResource & resource, const CGHeroInstance * hero);
int32_t waterWheelSpecialtyReward(const CGObjectInstance & object, const CGHeroInstance * hero);
}
