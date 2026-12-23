/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GuardForecast.h"
#include "RewardRows.h"
#include "AdventurePlanner.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include <array>
#include <cmath>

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

/// The largest number of creatures a visible quantity band can stand for. The last band has no
/// upper end; its figure keeps the proportion of the wider bands to the engine's estimate.
int largestCreatureCount(int band)
{
	static constexpr std::array<int,10> top{0, 4, 9, 19, 49, 99, 249, 499, 999, 4000};
	return top.at(std::clamp(band, 0, static_cast<int>(top.size()) - 1));
}

double largestStrength(const ArmyDescriptor & army)
{
	double result = 0;
	for(const auto & [slot, stack] : army)
		result += stack.getCreature()->getAIValue() * adventureSettings().strengthOf(stack.getCreature()->getId())
			* (army.isDetailed ? stack.getCount() : largestCreatureCount(stack.getCount()));
	return result;
}
}

GuardForecast forecastGuard(const CGHeroInstance & hero, const CCreatureSet & army, const CArmedInstance & defender)
{
	const auto attacker = rangedProfile(army, hero);
	RangedProfile guard;
	double visibleStrength = 0;
	const ArmyDescriptor visible(&defender, false);
	// Neutral hover text identifies the creature and public quantity band.
	// Use the engine's own midpoint and the creature's public base stats.
	for(const auto & [slot, stack] : visible)
	{
		const auto * creature = stack.getCreature();
		const int count = CCreature::estimateCreatureCount(stack.getCount());
		visibleStrength += count * creature->getAIValue() * adventureSettings().strengthOf(creature->getId());
		guard.health += static_cast<double>(count) * creature->getBaseHitPoints();
		guard.fastestApproach = std::max(guard.fastestApproach, static_cast<double>(creature->getBaseSpeed()));
		if(creature->getBaseShots() > 0)
			guard.volleyDamage += count * (0.5 * creature->getBaseDamageMin() + 0.5 * creature->getBaseDamageMax());
	}
	return {static_cast<uint64_t>(visibleStrength), 1.0 + openingAttrition(guard, attacker) - openingAttrition(attacker, guard),
		static_cast<uint64_t>(largestStrength(visible)), guard.health};
}

Opposition assessOpposition(const CGObjectInstance & obj, const CGHeroInstance & hero, CCallback & cb)
{
	const auto fromHero = [&](const CGObjectInstance & enemy) -> std::optional<Opposition>
	{
		InfoAboutHero info;
		if(!cb.getHeroInfo(&enemy, info, &hero))
			return std::nullopt;
		const double factor = enemyHeroFactor(static_cast<const CGHeroInstance &>(enemy).level);
		return Opposition{factor * std::max(0, info.army.getStrength()), factor * largestStrength(info.army)};
	};
	if(obj.ID == Obj::HERO)
	{
		if(const auto enemy = fromHero(obj))
			return *enemy;
	}
	if(obj.ID == Obj::TOWN)
	{
		InfoAboutTown info;
		if(cb.getTownInfo(&obj, info, &hero))
		{
			Opposition defenders{static_cast<double>(std::max(0, info.army.getStrength())), largestStrength(info.army)};
			// Town info describes the upper army. A visible visiting hero
			// can also defend the entrance before the town is captured.
			for(const auto * occupant : cb.getVisitableObjs(obj.visitablePos(), false))
			{
				if(occupant->ID != Obj::HERO || !occupant->getOwner().isValidPlayer()
					|| cb.getPlayerRelations(hero.getOwner(), occupant->getOwner()) != PlayerRelations::ENEMIES)
					continue;
				if(const auto visitor = fromHero(*occupant))
				{
					defenders.expected += visitor->expected;
					defenders.largest += visitor->largest;
				}
			}
			const auto & fights = adventureSettings().fights;
			const auto level = static_cast<size_t>(std::clamp<int>(info.fortLevel, 0, static_cast<int>(fights.walls.size()) - 1));
			return {defenders.expected * fights.walls[level], defenders.largest * fights.walls[level], fights.wallLoss[level]};
		}
	}
	switch(obj.ID.toEnum())
	{
	case Obj::MONSTER: case Obj::MINE: case Obj::GARRISON: case Obj::GARRISON2:
	case Obj::CREATURE_GENERATOR1: case Obj::CREATURE_GENERATOR2:
	case Obj::CREATURE_GENERATOR3: case Obj::CREATURE_GENERATOR4:
		if(const auto * guards = dynamic_cast<const CArmedInstance *>(&obj); guards && guards->stacksCount())
		{
			const auto forecast = forecastGuard(hero, hero, *guards);
			return {static_cast<double>(forecast.visibleStrength), static_cast<double>(forecast.largestStrength),
				forecast.lossFactor, forecast.health};
		}
		break;
	default:
		break;
	}
	return {};
}

double fieldStrength(const CGHeroInstance & hero)
{
	double result = 0;
	for(const auto & [slot, stack] : hero.Slots())
	{
		const auto efficiency = newHorizonsHeroes::stackLeadershipEfficiency(&hero,
			stack->getCreatureID(), stack->getCount(), &hero);
		result += stack->getPower() * std::sqrt(efficiency);
	}
	return std::max(1.0, result);
}

double fieldPower(const CGHeroInstance & hero)
{
	return fieldStrength(hero) * std::max(1.0, hero.getHeroStrength());
}
}
