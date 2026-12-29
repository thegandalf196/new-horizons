/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GuardForecast.h"
#include "RewardRows.h"
#include "AdventurePlanner.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/FightingTroops.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include <array>
#include <cmath>

namespace horizons
{
namespace
{
RangedProfile rangedProfile(const CGHeroInstance & hero)
{
	RangedProfile result;
	for(const auto & [slot, fighting] : newHorizonsHeroes::fightingTroops(hero))
	{
		const auto * stack = hero.getStackPtr(slot);
		const double count = fighting;
		result.health += count * stack->getMaxHealth();
		result.fastestApproach = std::max(result.fastestApproach, static_cast<double>(stack->getMovementRange()));
		if(shoots(*stack))
		{
			const double efficiency = newHorizonsHeroes::stackLeadershipEfficiency(
				&hero, stack->getCreatureID(), fighting, &hero);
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

/// Where the exact numbers are known, creatures that would wait outside the battle do not count.
/// Quantity bands stay whole: they do not tell whether a stack is over its hero's limit.
void leaveOutWaiting(ArmyDescriptor & known, const CCreatureSet & army)
{
	if(!known.isDetailed)
		return;
	const auto fighting = newHorizonsHeroes::fightingTroops(army);
	for(auto stack = known.begin(); stack != known.end();)
	{
		const auto count = fighting.find(stack->first);
		if(count == fighting.end())
			stack = known.erase(stack);
		else
			(stack++)->second.setCount(count->second);
	}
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

bool shoots(const CStackInstance & stack)
{
	return stack.hasBonusOfType(BonusType::SHOOTER) && !stack.hasBonusOfType(BonusType::CANNOT_SHOOT);
}

const RangedProfile & Attacker::profile() const
{
	if(!shooting)
		shooting = rangedProfile(hero);
	return *shooting;
}

bool isCounted(const CCallback & cb, const CGHeroInstance & hero, const CGCreature & army)
{
	return cb.isSeenNow(&army) && (army.inspectedBy.contains(hero.getOwner()) || hero.hasVisions(&army, BonusCustomSubtype::visionsMonsters));
}

GuardForecast forecastGuard(const Attacker & attacker, const CArmedInstance & defender, bool counted)
{
	RangedProfile guard;
	double visibleStrength = 0;
	const ArmyDescriptor visible(&defender, counted);
	// Neutral hover text identifies the creature and public quantity band, unless the number is known.
	// Use the engine's own midpoint and the creature's public base stats.
	for(const auto & [slot, stack] : visible)
	{
		const auto * creature = stack.getCreature();
		const int count = counted ? stack.getCount() : CCreature::estimateCreatureCount(stack.getCount());
		visibleStrength += count * creature->getAIValue() * adventureSettings().strengthOf(creature->getId());
		guard.health += static_cast<double>(count) * creature->getBaseHitPoints();
		guard.fastestApproach = std::max(guard.fastestApproach, static_cast<double>(creature->getBaseSpeed()));
		if(creature->getBaseShots() > 0)
			guard.volleyDamage += count * (0.5 * creature->getBaseDamageMin() + 0.5 * creature->getBaseDamageMax());
	}
	return {static_cast<uint64_t>(visibleStrength), 1.0 + openingAttrition(guard, attacker.profile()) - openingAttrition(attacker.profile(), guard),
		static_cast<uint64_t>(largestStrength(visible)), guard.health};
}

Opposition assessOpposition(const CGObjectInstance & obj, const Attacker & attacker, CCallback & cb)
{
	const auto & hero = attacker.hero;
	const auto fromHero = [&](const CGObjectInstance & enemy) -> std::optional<Opposition>
	{
		InfoAboutHero info;
		if(!cb.getHeroInfo(&enemy, info, &hero))
			return std::nullopt;
		leaveOutWaiting(info.army, static_cast<const CGHeroInstance &>(enemy));
		const double factor = enemyHeroFactor(static_cast<const CGHeroInstance &>(enemy).level);
		const double expected = factor * std::max(0, info.army.getStrength());
		return Opposition{expected, factor * largestStrength(info.army), expected};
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
			leaveOutWaiting(info.army, *static_cast<const CGTownInstance &>(obj).getUpperArmy());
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
			const double expected = defenders.expected * fights.walls[level];
			return {expected, defenders.largest * fights.walls[level], expected, 0, fights.wallLoss[level]};
		}
	}
	switch(obj.ID.toEnum())
	{
	case Obj::MONSTER: case Obj::MINE: case Obj::GARRISON: case Obj::GARRISON2:
	case Obj::CREATURE_GENERATOR1: case Obj::CREATURE_GENERATOR2:
	case Obj::CREATURE_GENERATOR3: case Obj::CREATURE_GENERATOR4:
		if(const auto * guards = dynamic_cast<const CArmedInstance *>(&obj); guards && guards->stacksCount())
		{
			// A wandering army is counted before the fight; what guards a building stays a band.
			const auto * army = dynamic_cast<const CGCreature *>(&obj);
			const auto forecast = forecastGuard(attacker, *guards, army && isCounted(cb, hero, *army));
			const auto expected = static_cast<double>(forecast.visibleStrength), largest = static_cast<double>(forecast.largestStrength);
			return {expected, largest, army ? expected : largest, forecast.health, forecast.lossFactor};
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
	for(const auto & [slot, count] : newHorizonsHeroes::fightingTroops(hero))
	{
		const auto * stack = hero.getStackPtr(slot);
		const auto efficiency = newHorizonsHeroes::stackLeadershipEfficiency(&hero,
			stack->getCreatureID(), count, &hero);
		result += static_cast<double>(CCreatureSet::strengthOf(*stack, count, 0)) * std::sqrt(efficiency);
	}
	return std::max(1.0, result);
}

double fieldPower(const CGHeroInstance & hero)
{
	return fieldStrength(hero) * std::max(1.0, hero.getHeroStrength());
}
}
