/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../lib/CCreatureHandler.h"
#include "../lib/battle/ShooterRule.h"
#include "../lib/bonuses/Bonus.h"
#include "../lib/bonuses/BonusList.h"
#include "../lib/bonuses/BonusSelector.h"
#include "../lib/bonuses/Limiters.h"
#include "../lib/bonuses/Propagators.h"
#include "../lib/entities/hero/ChampionClasses.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/army/CStackInstance.h"
#include "../lib/spells/CSpell.h"
#include "../lib/spells/HeroSpellCastContext.h"
#include <algorithm>
#include <cstdlib>

/// Which champion class a computer player takes: the passive that fits the hero's army and spells now.
/// All values are provisional estimates in percent of the fighting strength of an army.
namespace championClassAI
{
/// What a row that acts on creatures is worth to one stack.
inline double worthToStack(const Bonus & bonus, const CStackInstance & stack)
{
	const double amount = bonus.val;
	const bool shoots = battle::shoots(stack);
	switch(bonus.type)
	{
	case BonusType::GENERAL_DAMAGE_PREMY:
	case BonusType::STACK_HEALTH:
		return amount;
	case BonusType::PERCENTAGE_DAMAGE_BOOST:
		return shoots == (bonus.subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeRanged)) ? amount : 0;
	case BonusType::CREATURE_DAMAGE:
	{
		const auto * creature = stack.getCreature();
		return 200.0 * amount / std::max(1, creature->getBaseDamageMin() + creature->getBaseDamageMax());
	}
	case BonusType::RESISTANCE: // hundredths of a point; most attacks are melee attacks
		return amount / 100 * (bonus.subtype == BonusSubtypeID(BonusCustomSubtype(0)) ? 0.5 : 0.25);
	case BonusType::MORALE:
		return stack.hasBonusOfType(BonusType::UNDEAD) || stack.hasBonusOfType(BonusType::NON_LIVING) ? 0 : amount * 3;
	case BonusType::STACKS_SPEED:
		return amount * (shoots ? 1 : 3);
	case BonusType::STACKS_INITIATIVE_FLAT:
		return amount * 3;
	case BonusType::ABILITY_CHANCE_PERCENT:
		return stack.hasBonusOfType(BonusType::SPELL_AFTER_ATTACK) || stack.hasBonusOfType(BonusType::COMBAT_EVENT_TRIGGER)
			|| stack.hasBonusOfType(BonusType::DOUBLE_DAMAGE_CHANCE) ? amount / 3 : 0;
	case BonusType::KILL_DAMAGE: // two kills on average
		return amount * 2;
	case BonusType::CAST_ROUND_DAMAGE: // most rounds with Mana left
		return amount * 0.6;
	case BonusType::HATES_DEPLETED: // about one attack of three
		return amount / 3;
	default:
		return 0;
	}
}

/// What a row that acts on the hero or its spells is worth.
inline double worthToHero(const Bonus & bonus, const CGHeroInstance & hero)
{
	if(bonus.type == BonusType::MOVEMENT)
		return bonus.subtype == BonusSubtypeID(BonusCustomSubtype::heroMovementLand) ? bonus.val : 0;
	if(!hero.hasSpellbook())
		return 0;
	const auto known = hero.getSpellsInSpellbook();
	const auto knows = [&known](const auto & condition)
	{
		return std::ranges::any_of(known, [&condition](const SpellID & id)
			{ const auto * spell = id.toSpell(); return spell && spell->isCombat() && condition(*spell); });
	};
	const auto damages = [](const CSpell & spell) { return spell.isDamage() && spell.isMagical(); };
	switch(bonus.type)
	{
	case BonusType::ELEMENTAL_SPELL_DAMAGE:
		return knows([&](const CSpell & spell) { return damages(spell) && (bonus.subtype == BonusSubtypeID()
			|| spell.getDamageElement() == static_cast<SpellDamageElement>(bonus.subtype.getNum())); }) ? bonus.val * 0.5 : 0;
	case BonusType::RESISTANCE_PENETRATION: // hundredths of a point
		return knows(damages) ? bonus.val / 200.0 : 0;
	case BonusType::SPECIFIC_SPELL_DAMAGE:
		return known.contains(bonus.subtype.as<SpellID>()) ? bonus.val * 0.2 : 0;
	case BonusType::SPELL_COST_PERCENTAGE:
		return knows([](const CSpell &) { return true; }) ? -bonus.val * 0.5 : 0;
	case BonusType::SPELL_DURATION:
		return knows([](const CSpell & spell) { return spell.isNegative() && !spell.isDamage(); }) ? bonus.val * 5 : 0;
	case BonusType::SPELL_EFFECTIVENESS:
		return knows([&](const CSpell & spell) { return newHorizonsMagic::helpfulOrHarmful(spell) == bonus.subtype; }) ? bonus.val * 0.5 : 0;
	case BonusType::HELPFUL_SPELLS_STAY:
		return knows([](const CSpell & spell) { return spell.isPositive(); }) ? 2 : 0;
	case BonusType::SPELL_DAMAGE_MENDS_UNDEAD:
		return knows(damages) && std::ranges::any_of(hero.Slots(), [](const auto & slot) { return slot.second->hasBonusOfType(BonusType::UNDEAD); })
			? bonus.val * 0.4 : 0;
	case BonusType::SPELL_STREAK_EFFECTIVENESS: // the third spell of a battle is a usual one
		return knows([](const CSpell &) { return true; }) ? bonus.val : 0;
	case BonusType::SPELL_OPENS_WOUNDS:
		return knows(damages) ? bonus.val * 0.4 : 0;
	default:
		return 0;
	}
}

inline double worth(const Bonus & bonus, const CGHeroInstance & hero)
{
	if(bonus.propagator) // Only the enemy side feels it: Morale of its creatures, prices of its hero.
		return std::abs(bonus.val) * (bonus.type == BonusType::MORALE ? 3 : 0.3);
	if(const double own = worthToHero(bonus, hero); own > 0)
		return own;
	const auto * moment = dynamic_cast<const HasAnotherBonusLimiter *>(bonus.limiter.get());
	const bool oneRound = moment && moment->type == BonusType::BATTLE_MOMENT;
	const BonusList undecided;
	double total = 0;
	double reached = 0;
	for(const auto & [slot, stack] : hero.Slots())
	{
		const double strength = stack->getPower();
		total += strength;
		if(bonus.limiter && !oneRound)
		{
			const auto present = stack->getAllBonuses(Selector::all);
			if(bonus.limiter->limit(BonusLimitationContext{bonus, *stack, *present, undecided}) != ILimiter::EDecision::ACCEPT)
				continue;
		}
		reached += strength * worthToStack(bonus, *stack);
	}
	constexpr double SHARE_OF_FIRST_ROUND = 0.4;
	return total > 0 ? reached / total * (oneRound ? SHARE_OF_FIRST_ROUND : 1) : 0;
}

/// A passive that the game does not have yet is worth nothing.
inline double score(const newHorizonsHeroes::ChampionClass & champion, const CGHeroInstance & hero)
{
	double result = 0;
	for(const auto & bonus : champion.heroBonuses(hero.wornItemCount()))
		result += worth(*bonus, hero);
	return result;
}

/// The index of the better class; the first one when both are worth the same.
inline int choose(const CGHeroInstance & hero)
{
	const auto * rules = hero.getChampionClassRules();
	return rules && score(rules->classes[1], hero) > score(rules->classes[0], hero) ? 1 : 0;
}
}
