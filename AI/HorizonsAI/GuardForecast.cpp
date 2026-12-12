/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GuardForecast.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"

namespace horizons
{
namespace
{
struct RangedProfile
{
	double health = 0;
	double volleyDamage = 0;
	double fastestApproach = 1;
};

RangedProfile rangedProfile(const CCreatureSet & army, const CGHeroInstance & hero)
{
	RangedProfile result;
	for(const auto & [slot, stack] : army.Slots())
	{
		const double count = stack->getCount();
		result.health += count * stack->getMaxHealth();
		result.fastestApproach = std::max(result.fastestApproach, static_cast<double>(stack->getMovementRange()));
		if(stack->hasBonusOfType(BonusType::SHOOTER))
		{
			const double efficiency = newHorizonsHeroes::stackLeadershipEfficiency(
				&hero, stack->getCreatureID(), stack->getCount(), &army);
			result.volleyDamage += count * efficiency * (0.5 * stack->getMinDamage(true) + 0.5 * stack->getMaxDamage(true));
		}
	}
	return result;
}

double openingAttrition(const RangedProfile & shooter, const RangedProfile & opponent)
{
	if(opponent.health <= 0)
		return 0;
	// Typical deployment leaves roughly ten hexes to close. Credit at most
	// two half-damage long-range volleys; both armies can inflict attrition.
	const double volleys = std::clamp(10.0 / opponent.fastestApproach - 1.0, 0.0, 2.0);
	return std::min(0.35, 0.5 * volleys * shooter.volleyDamage / opponent.health);
}
}

GuardForecast forecastGuard(const CGHeroInstance & hero, const CCreatureSet & army, const CArmedInstance & defender)
{
	const auto attacker = rangedProfile(army, hero);
	RangedProfile guard;
	uint64_t visibleStrength = 0;
	// Neutral hover text identifies the creature and public quantity band.
	// Use the engine's own midpoint and the creature's public base stats.
	for(const auto & [slot, stack] : ArmyDescriptor(&defender, false))
	{
		const auto * creature = stack.getCreature();
		const int count = CCreature::estimateCreatureCount(stack.getCount());
		visibleStrength += static_cast<uint64_t>(count) * creature->getAIValue();
		guard.health += static_cast<double>(count) * creature->getBaseHitPoints();
		guard.fastestApproach = std::max(guard.fastestApproach, static_cast<double>(creature->getBaseSpeed()));
		if(creature->getBaseShots() > 0)
			guard.volleyDamage += count * (0.5 * creature->getBaseDamageMin() + 0.5 * creature->getBaseDamageMax());
	}
	return {visibleStrength, 1.0 + openingAttrition(guard, attacker) - openingAttrition(attacker, guard)};
}
}
