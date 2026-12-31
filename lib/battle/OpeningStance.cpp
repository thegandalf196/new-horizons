/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "OpeningStance.h"
#include "CBattleInfoCallback.h"
#include "HeroCommand.h"
#include "HeroCommandRules.h"
#include "IBattleState.h"
#include "../entities/hero/HeroAttributeScale.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/army/CStackInstance.h"
#include "../spells/CSpell.h"

namespace openingStance
{
namespace
{
/// One army's strength in a round, in hit points.
struct Strength
{
	double health = 0;
	double shooterHealth = 0;
	double melee = 0;
	double shots = 0;
	double spell = 0;
};

/// The strongest damage spell that the hero can pay for. A hero of the sword casts in half of the rounds.
double expectedSpell(const CGHeroInstance * hero)
{
	if(!hero || !hero->hasSpellbook())
		return 0;
	int64_t best = 0;
	for(const auto & id : hero->getSpellsInSpellbook())
	{
		const auto * spell = id.toSpell();
		if(spell && spell->isCombat() && spell->isDamage() && hero->getSpellCost(spell) <= hero->getManaAvailable())
			best = std::max(best, spell->calculateDamage(hero));
	}
	const auto rating = [hero](PrimarySkill skill) { return heroAttributes::rating(*hero, skill); };
	const bool ofTheSword = rating(PrimarySkill::ATTACK) + rating(PrimarySkill::DEFENSE)
		> rating(PrimarySkill::SPELL_POWER) + rating(PrimarySkill::KNOWLEDGE);
	return ofTheSword ? static_cast<double>(best) / 2 : static_cast<double>(best);
}

/// Reads the armies, not the battle's stacks: those have no health until the battle is running.
Strength strengthOf(const CBattleInfoCallback & battle, BattleSide side)
{
	Strength result;
	const auto * army = battle.getBattle()->getSideArmy(side);
	if(!army)
		return result;
	for(const auto & [slot, stack] : army->Slots())
	{
		const bool shoots = stack->hasBonusOfType(BonusType::SHOOTER);
		const auto health = static_cast<double>(stack->getCount()) * stack->getMaxHealth();
		const double damage = stack->getCount() * (stack->getMinDamage(shoots) + stack->getMaxDamage(shoots)) / 2.0
			* (1.0 + 0.05 * std::max(0, stack->getAttack(shoots)));
		result.health += health;
		result.shooterHealth += shoots ? health : 0.0;
		(shoots ? result.shots : result.melee) += damage;
	}
	result.spell = expectedSpell(battle.getBattle()->getSideHero(side));
	return result;
}

/// Gains less prices, as shares of the armies; all four stances on one scale.
double worth(HeroCommand stance, const heroCommands::CommandValues & values, const Strength & own, const Strength & foe)
{
	const double gain = values.percent / 100.0;
	const double price = values.pricePercent / 100.0;
	const double ownMelee = own.melee / std::max(1.0, foe.health);
	const double ownShots = own.shots / std::max(1.0, foe.health);
	const double foeMelee = foe.melee / std::max(1.0, own.health);
	const double foeShots = foe.shots / std::max(1.0, own.health);
	const double foeSpell = foe.spell / std::max(1.0, own.health);
	switch(stance)
	{
	case HeroCommand::HOLD_THE_LINE:
	{
		// Shooters stay where they are. The others can wait only while the enemy has to come to them.
		constexpr double WALKERS_THAT_STAND = 0.5;
		const double shooters = own.shooterHealth / std::max(1.0, own.health);
		const double standing = ownShots > foeShots ? 1.0 : shooters + WALKERS_THAT_STAND * (1.0 - shooters);
		return gain * standing * (foeMelee + foeShots) - price * (ownMelee + ownShots);
	}
	case HeroCommand::PRESS_THE_ATTACK:
		return gain * ownMelee - price * (foeMelee + foeShots);
	case HeroCommand::SPREAD_OUT:
		return gain * (foeShots + foeSpell) - price * foeMelee;
	case HeroCommand::VOLLEY:
		return gain * ownShots - price * (foeShots + foeSpell);
	default:
		return 0;
	}
}
}

HeroCommand choose(const CBattleInfoCallback & battle, BattleSide side)
{
	if(!battle.getBattle() || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER))
		return HeroCommand::NONE;
	const auto * hero = battle.getBattle()->getSideHero(side);
	const auto & rules = battle.getBattle()->getHeroCommandRules();
	if(!hero || !heroCommands::enabled(rules))
		return HeroCommand::NONE;
	const auto own = strengthOf(battle, side);
	const auto foe = strengthOf(battle, CBattleInfoEssentials::otherSide(side));
	auto result = HeroCommand::NONE;
	double most = 0;
	for(const auto stance : heroCommands::STANCES)
	{
		const auto values = heroCommands::standingStanceValues(rules, *hero, stance);
		if(!values)
			continue;
		const double value = worth(stance, *values, own, foe);
		if(result == HeroCommand::NONE || value > most)
		{
			most = value;
			result = stance;
		}
	}
	return result;
}
}
