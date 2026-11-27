/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../../lib/ResourceSet.h"
class CGHeroInstance;
namespace Rewardable { struct Reward; }
namespace NK2AI
{
int32_t wiseBenefactorTeachingReward(const CGHeroInstance * hero, const Rewardable::Reward & reward, TResource gold);
}
