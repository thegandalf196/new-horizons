/* ItemEffectScore.cpp, part of VCMI engine; GNU General Public License v2.0 or later */
#include "StdInc.h"
#include "ItemEffectScore.h"

#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/bonuses/Limiters.h"
#include "../../lib/entities/hero/CompiledPerkCatalogue.h"
#include "../../lib/entities/hero/HomelandRegalia.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace NK2AI::itemEffectScore
{
int32_t worth(const Bonus & bonus)
{
	switch(bonus.type)
	{
		case BonusType::GENERAL_DAMAGE_PREMY:
			return bonus.val * 1000;
		case BonusType::JOUSTING: // for each hex; about four hexes in a charge
			return bonus.val * 2000;
		case BonusType::DOUBLE_DAMAGE_CHANCE:
			return bonus.val * 700;
		case BonusType::HATES_TRAIT: // most enemies are living
			return bonus.val * (bonus.subtype == BonusSubtypeID(BonusTypeID(BonusType::LIVING)) ? 800 : 200);
		case BonusType::ENEMY_DEFENCE_REDUCTION:
			return bonus.val * 400;
		case BonusType::STACKS_INITIATIVE_BASE:
		case BonusType::STACKS_INITIATIVE_FLAT:
			return bonus.val * 3000;
		case BonusType::RESISTANCE_PENETRATION: // basis points
			return bonus.val * 3;
		case BonusType::ELEMENTAL_SPELL_DAMAGE_RECEIVED:
			return -bonus.val * 50;
		case BonusType::COMBAT_MANA_BONUS:
			return bonus.val * 800;
		case BonusType::SIEGE_RATING:
			return bonus.val * 200;
		case BonusType::SPELL_IMMUNITY:
			return 1000;
		case BonusType::DIPLOMACY_ARMY_STRENGTH_MULTIPLIER: // percent of the real strength
			return (bonus.val - 100) * 100;
		case BonusType::SCHOOL_SPELL_POWER: // a point of Spell Power for one School in about three
			return bonus.val * 2000;
		case BonusType::SPELL_COST_PERCENTAGE:
			return -bonus.val * 200;
		case BonusType::ENEMY_SPELL_COST:
			return bonus.val * 1000;
		case BonusType::FIRST_REPEATED_SPELL_FREE:
			return 3000;
		case BonusType::FIRST_SPELL_DURATION:
			return bonus.val * 1000;
		case BonusType::HATES_FACTION: // one enemy in nine
			return bonus.val * 100;
		case BonusType::HATES_LEVEL: // two levels of seven, and the strongest
			return bonus.val * 250;
		case BonusType::RETALIATION_DAMAGE: // while it Holds
			return bonus.val * 150;
		case BonusType::OPPORTUNITY_ATTACKS:
			return bonus.val * 3000;
		case BonusType::MELEE_SWEEP:
			return bonus.val * 250;
		case BonusType::ROUND_MENDING:
			return 5000 + bonus.val * 50;
		case BonusType::FALLEN_ENEMIES_RISE:
			return bonus.val * 250;
		case BonusType::MANA_FROM_FALLEN:
			return bonus.val * 1400;
		case BonusType::EXECUTION_DREAD:
			return bonus.val * 5000;
		case BonusType::FIRST_SPELL_POWER:
			return bonus.val * 1000;
		case BonusType::ELEMENT_SPELL_SLOW:
			return bonus.val * 2000;
		case BonusType::LENT_PERK:
			return 5000;
		case BonusType::LENT_PERK_CHOICE:
			return 8000;
		case BonusType::SUPPLY_RATING: // only while a tent or a cart works
			return bonus.val * 100;
		case BonusType::HATES_DEPLETED: // about one attack of three
			return bonus.val * 300;
		case BonusType::FORTIFICATION_DAMAGE_RECEIVED: // only in a siege
			return -bonus.val * 60;
		case BonusType::FIRST_SPELL_COST:
			return -bonus.val * 1000;
		case BonusType::SMALL_LOSSES_RETURN:
			return bonus.val * 400;
		case BonusType::HOMELAND_REGALIA: // almost one rank of the strongest Skill of a hero
			return 20000;
		case BonusType::FIRST_ORDER_LASTS:
			return 8000;
		case BonusType::HOLDING_RETALIATIONS: // while it Holds
			return bonus.val * 6000;
		case BonusType::OPENING_CATAPULT: // only in a siege
			return 3000;
		case BonusType::CHANGED_ELEMENT_DAMAGE: // about one spell of two
			return bonus.val * 200;
		case BonusType::ENEMY_FIRST_SPELL_COST:
			return bonus.val * 60;
		case BonusType::HERO_SPELL_DAMAGE_RECEIVED: // for one level of spells
			return -bonus.val * 30;
		case BonusType::COMBAT_EVENT_TRIGGER: // healing by the damage dealt, basis points
			return bonus.subtype == BonusSubtypeID(ScriptID(ScriptID::decode("core:vampirism"))) ? bonus.val * 5 : 0;
		case BonusType::RESISTED_SPELL_DURATION:
			return -bonus.val * 30;
		case BonusType::NEUTRAL_JOINING_THRESHOLD:
			return bonus.val * 400;
		case BonusType::PASSES_NEUTRAL_ARMY:
			return 2000;
		case BonusType::GOLD_FROM_FALLEN_ENEMIES:
			return bonus.val * 400;
		case BonusType::ORDER_EFFICIENCY:
			return bonus.val * 500;
		case BonusType::ELEMENT_SPELL_COST:
			return -bonus.val * 1600;
		case BonusType::FIRST_SCHOOL_SPELL_FREE:
			return 3000;
		case BonusType::WEEKDAY_SPELL_POWER: // the School of the day is not always the hero's
			return bonus.val * 1500;
		case BonusType::JOINING_PRICE:
			return -bonus.val * 60;
		case BonusType::QUICK_VICTORY_MOVEMENT:
			return bonus.val * 150;
		case BonusType::SINGLE_SPELL_POWER: // one bonus for each spell of a group
			return bonus.val * 300;
		case BonusType::SHOOTING_RANGE:
			return bonus.val * 800;
		case BonusType::WAIT_ATTACK_DAMAGE:
			return bonus.val * 200;
		case BonusType::ENEMY_MORALE_REDUCTION:
			return bonus.val * 30;
		case BonusType::AFFLICTION_DAMAGE_RECEIVED:
			return -bonus.val * 20;
		case BonusType::FIRST_FALLEN_RISES:
			return bonus.val * 200;
		case BonusType::SINGLE_SPELL_COST:
			return -bonus.val * 40;
		case BonusType::BUILDING_COST: // only while the hero stands in a town that builds
			return -bonus.val * 200;
		case BonusType::RECRUITMENT_COST:
			return -bonus.val * 500;
		case BonusType::POISON_DAMAGE:
			return bonus.val * 60;
		case BonusType::FIRST_MELEE_DAMAGE: // one attack of about four
			return bonus.val * 250;
		case BonusType::MELEE_BURN:
			return bonus.val * 500;
		case BonusType::SPELL_ARC:
		case BonusType::SPELL_SECOND_TARGET:
			return bonus.val * 60;
		case BonusType::ROUND_CLEANSE:
			return bonus.val * 5000;
		case BonusType::OPENING_BLOOD_PRICE: // creatures lost in every battle
			return -bonus.val * 1200;
		case BonusType::OPEN_PAGE_SPELL:
			return bonus.val * 1000;
		case BonusType::FIRST_HOSTILE_SPELL: // one spell of about four
			return bonus.val * 100;
		case BonusType::SPELL_SLOW_REDUCTION:
			return bonus.val * 60;
		case BonusType::FIRE_WALL_PROTECTION:
			return 800;
		case BonusType::SPELL_ECHO:
			return bonus.val * 40;
		case BonusType::BLOODIED_ENEMY_MORALE:
			return -bonus.val * 1000;
		case BonusType::FIRST_LOSS_MORALE:
			return bonus.val * 600;
		case BonusType::LOSSES_RETURN:
			return bonus.val * 300;
		case BonusType::FALLEN_BECOME_SKELETONS: // only the weakest kinds are wiped out in a won battle
			return bonus.val * 60;
		case BonusType::TOWN_VISIT_GOLD:
			return bonus.val * 5;
		case BonusType::VISIT_MOVEMENT:
			return bonus.val * 80;
		case BonusType::EMPTY_TOWN_GOLD:
			return bonus.val * 40;
		case BonusType::ROUGH_TERRAIN_DISCOUNT:
			return bonus.val * 60;
		case BonusType::NO_TERRAIN_PENALTY: // one kind of ground
			return 800;
		case BonusType::DISGUISED:
			return 500;
		case BonusType::MARKETPLACE_ACCESS:
			return bonus.val * 1000;
		case BonusType::GUARDED_TREASURE:
			return bonus.val * 60;
		case BonusType::LEVEL_OFFER_SWAP:
			return 3000;
		case BonusType::MIRRORED_SPELL:
			return bonus.val * 700;
		case BonusType::WEEKLY_OPENING_SPELL:
			return 2000;
		case BonusType::KEEPS_LAST_SPELL:
			return 8000;
		case BonusType::MAGIC_MIRROR: // once in a battle for the whole army
			return bonus.source == BonusSource::ARTIFACT ? 9000 : 0;
		case BonusType::ORDER_DAMAGE: // while that Order is active
			return bonus.val * 200;
		default:
			return 0;
	}
}

double reach(const CGHeroInstance & hero, const Bonus & bonus)
{
	// A perk is lent only to a hero who knows its Skill, and is worth nothing to one who has the perk.
	if(bonus.type == BonusType::LENT_PERK)
	{
		const std::string skillId = bonus.stacking.substr(0, bonus.stacking.find('.'));
		const auto perk = hero.getPerkId(skillId, bonus.stacking);
		const auto * catalogue = hero.getPerkState().compiledCatalogue();
		const auto * definition = catalogue ? catalogue->definition(perk) : nullptr;
		return definition && hero.getSecSkillLevel(definition->skill) >= definition->requiredRank
			&& !hero.getPerkState().hasSelection(perk) ? 1 : 0;
	}
	if(bonus.type == BonusType::LENT_PERK_CHOICE)
		return std::ranges::any_of(hero.secSkills, [](const auto & skill) { return skill.second >= MasteryLevel::EXPERT; }) ? 1 : 0;
	if(bonus.type == BonusType::HOMELAND_REGALIA)
		return homelandRegalia::skillOfTown(hero).empty() ? 0 : 1;
	const bool forSpells = bonus.type == BonusType::SCHOOL_SPELL_POWER || bonus.type == BonusType::SPELL_COST_PERCENTAGE;
	if(!forSpells)
		return shareOfArmy(hero, bonus);
	if(!hero.hasSpellbook())
		return 0;
	return bonus.subtype == BonusSubtypeID() || hero.valOfBonuses(BonusType::MAGIC_SCHOOL_SKILL, bonus.subtype) > 0 ? 1 : 0;
}

double shareOfArmy(const CGHeroInstance & hero, const Bonus & bonus)
{
	if(!bonus.limiter)
		return 1;
	const auto defending = std::make_shared<Bonus>(BonusDuration::STACK_GETS_TURN, BonusType::UNIT_DEFENDING,
		BonusSource::OTHER, 0, BonusSourceID());
	const BonusList undecided;
	double total = 0;
	double reached = 0;
	for(const auto & [slot, stack] : hero.Slots())
	{
		const double strength = stack->getPower();
		total += strength;
		const auto present = stack->getAllBonuses(Selector::all);
		BonusList whileDefending(*present);
		whileDefending.push_back(defending);
		if(bonus.limiter->limit(BonusLimitationContext{bonus, *stack, *present, undecided}) == ILimiter::EDecision::ACCEPT)
			reached += strength;
		else if(bonus.limiter->limit(BonusLimitationContext{bonus, *stack, whileDefending, undecided}) == ILimiter::EDecision::ACCEPT)
			reached += strength / 2;
	}
	return total > 0 ? reached / total : 0;
}
}
