/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BeastValuations.h"
#include "HeroActions.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/BeastAbility.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/battle/Unit.h"

namespace
{
int64_t lasting(const battle::Unit & target, int64_t damage)
{
	if(damage >= target.getAvailableHealth())
		return target.getAvailableHealth();
	const int64_t top = target.getFirstHPleft();
	if(damage < top)
		return 0;
	const int64_t full = std::max<int64_t>(1, target.getMaxHealth());
	return top + (damage - top) / full * full;
}
}

DamageRange horizonsCombat::lastingDamage(const battle::Unit & target, const DamageRange & damage)
{
	if(!beastAbility::has(target, beastAbility::Ability::IMMORTAL_FLESH))
		return damage;
	return {lasting(target, damage.min), lasting(target, damage.max)};
}

double horizonsCombat::parasitismValue(const BattleAttackInfo & attack, int64_t expectedDamage)
{
	if(!attack.attacker || !attack.defender)
		return 0;
	const auto remaining = attack.defender->getAvailableHealth() - expectedDamage;
	if(remaining <= 0)
		return 0;
	// A fresh infestation only; hitting the same stack again merely refreshes it.
	const auto plan = hazardousBeasts::infestation(attack, expectedDamage);
	if(plan.add.empty() || !plan.remove.empty())
		return 0;
	// The infested still have to die, so count half of the flies their Health would hatch.
	const double pool = static_cast<double>(remaining) * hazardousBeasts::PARASITISM_POOL_PERMILLE / 1000;
	return 0.5 * healthValue(*attack.attacker, pool);
}

double horizonsCombat::clutchValue(const battle::Unit & wyverns)
{
	if(!hazardousBeasts::laysEggs(wyverns) || hazardousBeasts::clutchPending(wyverns))
		return 0;
	const auto count = hazardousBeasts::hatchCount(wyverns);
	// The brood leaves after the battle, so it is worth half of a lasting stack.
	return count > 0 ? 0.5 * healthValue(wyverns, static_cast<double>(count) * wyverns.getMaxHealth()) : 0;
}
