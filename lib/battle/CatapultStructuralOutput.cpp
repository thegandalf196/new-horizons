/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsCartEffects.h"
#include "../entities/hero/NewHorizonsDungeonAdventureSpecialties.h"
#include "CBattleInfoCallback.h"
#include "NewHorizonsMachineSpecialties.h"
#include "Unit.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include <algorithm>
#include <limits>
namespace
{
// Keep a common denominator through specialty, equipment, hit quality and
// reduced activation. Saturating at the final return limit prevents overflow
// without discarding a fractional contribution that can affect the final HP.
constexpr int64_t DENOMINATOR = 1000000;
constexpr int64_t LIMIT = int64_t{std::numeric_limits<int32_t>::max()} * DENOMINATOR;
int64_t product(int64_t a, int64_t b)
{
	if(a <= 0 || b <= 0) return 0;
	return a > LIMIT / b ? LIMIT : std::min(LIMIT, a * b);
}
int64_t sum(int64_t a, int64_t b)
{
	return a > LIMIT - b ? LIMIT : a + b;
}
}
int32_t CBattleInfoCallback::battleGetCatapultStructuralDamage(
	const battle::Unit * attacker, int32_t hitQuality) const
{
	// This callback is called at the catapult boundary, where the machine type
	// is already known. Some legacy adapters provide a lightweight Unit proxy
	// without creature identity, so do not rediscover its type here.
	if(!attacker || hitQuality <= 0)
		return 0;

	int64_t ordinary = 1;
	int64_t wagon = 0;
	if(const auto * hero = battleGetOwnerHero(attacker);
		hero && hero->getCapabilityRules()["rulesetVersion"].Integer() >= 3)
	{
		if(const auto siege = hero->getSiegeCapabilities())
		{
			ordinary = std::max(0, newHorizonsMachineSpecialties::catapultStructuralOutput(
				*hero, *attacker, siege->siegeRating, siege->catapultStructuralDamage));
			const auto base = hero->getCapturedSiegeOutput(0, "catapultStructuralDamage");
			if(newHorizonsCartEffects::equipped(*this, hero, FactionID::CASTLE)
				&& (!attacker->unitType() || attacker->isCatapult()))
				wagon = product(std::max(0, base), newHorizonsCartEffects::wagonBasisPoints(newHorizonsCartEffects::cartScaling(hero)));
		}
	}
	const auto sapper = attacker->unitType() && attacker->isCatapult()
		? newHorizonsHeroes::siegeSapperStructuralDamagePercent(battleGetOwnerHero(attacker)) : 0;
	const auto specialty = product(product(ordinary, int64_t{100} + sapper), 100);
	const auto structuralOutput = product(product(sum(specialty, wagon), std::min(hitQuality, 2)),
		battleGetActivationOutputPercent(attacker));
	return static_cast<int32_t>(structuralOutput / DENOMINATOR);
}
