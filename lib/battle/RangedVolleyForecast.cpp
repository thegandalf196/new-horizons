/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RangedVolleyForecast.h"

#include "CBattleInfoCallback.h"
#include "CUnitState.h"
#include "../CStack.h"
#include "../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace rangedVolley
{
int shots(const CBattleInfoCallback & battle, const CStack & shooter)
{
	int result = shooter.getTotalAttacks(true);
	if(const auto * hero = battle.battleGetFightingHero(shooter.unitSide()))
		result += hero->valOfBonuses(BonusType::HERO_GRANTS_ATTACKS, BonusSubtypeID(shooter.creatureId()));
	if(shooter.shots.isLimited())
		result = std::min(result, shooter.shots.available());
	return std::max(1, result);
}

DamageEstimation total(const battle::Unit & target, const DamageEstimation & oneShot, int shots)
{
	DamageEstimation result = oneShot;
	if(shots <= 1)
		return result;
	const auto killed = [&target](int64_t damage)
	{
		auto state = target.acquireState();
		state->damage(damage);
		return static_cast<int64_t>(target.getCount() - state->getCount());
	};
	const int64_t health = target.getAvailableHealth();
	result.damage.min = std::min(health, oneShot.damage.min * shots);
	result.damage.max = std::min(health, oneShot.damage.max * shots);
	result.kills.min = killed(result.damage.min);
	result.kills.max = killed(result.damage.max);
	return result;
}
}

VCMI_LIB_NAMESPACE_END
