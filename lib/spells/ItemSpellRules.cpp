/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemSpellRules.h"
#include "SpellCostDiscount.h"

#include "CSpell.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsSpellcraft.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/WisdomCombatState.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusCustomTypes.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/hero/HeroAttributeScale.h"
#include "../mapObjects/CGHeroInstance.h"

#include <vcmi/spells/Caster.h>

namespace itemSpellRules
{
namespace
{
/// Sum of a bonus that names a School, or no School for all spells.
int32_t forSchoolOrAll(const CGHeroInstance & hero, const spells::Spell & spell, BonusType type)
{
	int32_t result = hero.valOfBonuses(type, BonusSubtypeID());
	for(const auto school : hero.getSpellSchools(&spell))
		result += hero.valOfBonuses(type, BonusSubtypeID(school));
	return result;
}

/// Each day of the week favours one School, always in the same order; the seventh day half as much all of them.
int32_t fromTheStars(const CGHeroInstance & hero, const spells::Spell & spell)
{
	static constexpr std::array SCHOOLS = {"new-horizons:light", "new-horizons:nature", "new-horizons:havoc",
		"new-horizons:sorcery", "new-horizons:chaos", "new-horizons:shadow"};
	const auto schools = hero.getSpellSchools(&spell);
	if(!hero.cb || schools.empty())
		return 0;
	const int power = hero.valOfBonuses(BonusType::WEEKDAY_SPELL_POWER);
	const size_t day = std::max(1, hero.cb->getCalendar().getDayOfWeek());
	if(day > SCHOOLS.size())
		return power / 2;
	return vstd::contains(schools, SpellSchool(SpellSchool::decode(SCHOOLS[day - 1]))) ? power : 0;
}

bool lastsRounds(const CGHeroInstance & hero, const CSpell & spell)
{
	return (spell.isPositive() || spell.isNegative())
		&& newHorizonsSpellcraft::roundTemporary(spell, std::clamp(hero.getEffectLevel(&spell), 0, 3));
}

/// The completed casts of a hero who fights in this battle; nothing for any other hero.
const WisdomCombatState * castsInBattle(const CGHeroInstance & hero, const CBattleInfoCallback & battle)
{
	const auto * state = battle.getBattle();
	const auto side = state ? battle.playerToSide(hero.getCasterOwner()) : BattleSide::NONE;
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || state->getSideHero(side) != &hero)
		return nullptr;
	return &state->getWisdomCombatState(side);
}
}

bool firstSpellWaits(const IBonusBearer & hero)
{
	static const CSelector spent = Selector::type()(BonusType::FIRST_SPELL_POWER).And(Selector::sourceTypeSel(BonusSource::OTHER));
	return hero.hasBonusOfType(BonusType::FIRST_SPELL_POWER) && !hero.hasBonus(spent);
}

int32_t firstSpellPenetration(const IBonusBearer & hero)
{
	if(!hero.mayHaveBonusType(BonusType::FIRST_SPELL_POWER) || !firstSpellWaits(hero))
		return 0;
	const auto item = hero.getBonus(Selector::type()(BonusType::FIRST_SPELL_POWER));
	return item && item->parameters ? item->parameters->toNumber() * 100 : 0;
}

int32_t spellPowerRating(const CGHeroInstance & hero, const spells::Spell & spell, int32_t ownSpellPower)
{
	int64_t result = ownSpellPower;
	if(hero.hasBonusOfType(BonusType::SCHOOL_SPELL_POWER))
		result += forSchoolOrAll(hero, spell, BonusType::SCHOOL_SPELL_POWER);
	if(hero.hasBonusOfType(BonusType::SINGLE_SPELL_POWER))
		result += hero.valOfBonuses(BonusType::SINGLE_SPELL_POWER, BonusSubtypeID(spell.getId()));
	if(firstSpellWaits(hero))
		result += hero.valOfBonuses(BonusType::FIRST_SPELL_POWER);
	if(hero.hasBonusOfType(BonusType::WEEKDAY_SPELL_POWER))
		result += fromTheStars(hero, spell);
	result = heroAttributes::rating(hero, static_cast<int32_t>(std::clamp<int64_t>(result, 0, std::numeric_limits<int32_t>::max())));
	if(hero.hasBonusOfType(BonusType::HERO_SPELL_POWER_PERCENTAGE))
		result = result * std::max(0, 100 + hero.valOfBonuses(BonusType::HERO_SPELL_POWER_PERCENTAGE)) / 100;
	return static_cast<int32_t>(std::clamp<int64_t>(result, 0, std::numeric_limits<int32_t>::max()));
}

int32_t reducedCost(const CGHeroInstance & hero, const spells::Spell & spell, int32_t cost)
{
	if(cost <= 0)
		return cost;
	int64_t result = cost;
	const bool ownPrice = hero.hasBonusOfType(BonusType::SINGLE_SPELL_COST);
	if(ownPrice || hero.hasBonusOfType(BonusType::SPELL_COST_PERCENTAGE))
	{
		int64_t percent = 100 + forSchoolOrAll(hero, spell, BonusType::SPELL_COST_PERCENTAGE);
		if(ownPrice)
			percent += hero.valOfBonuses(BonusType::SINGLE_SPELL_COST, BonusSubtypeID(spell.getId()));
		result = spellCostDiscount::apply(result, std::max<int64_t>(0, percent));
	}
	if(hero.hasBonusOfType(BonusType::ELEMENT_SPELL_COST))
		if(const auto * definition = spell.getId().toSpell(); definition && definition->getDamageElement() != SpellDamageElement::NONE)
			result += hero.valOfBonuses(BonusType::ELEMENT_SPELL_COST, BonusCustomSubtype(static_cast<int>(definition->getDamageElement())));
	return static_cast<int32_t>(std::max<int64_t>(1, result));
}

int32_t addedByEnemy(const CGHeroInstance & enemy, int32_t spellLevel)
{
	if(spellLevel <= 0 || !enemy.hasBonusOfType(BonusType::ENEMY_SPELL_COST))
		return 0;
	return std::max(0, enemy.valOfBonuses(BonusType::ENEMY_SPELL_COST, BonusSubtypeID(BonusCustomSubtype::spellLevel(spellLevel))));
}

int32_t addedToFirstSpell(const CGHeroInstance & enemy, const WisdomCombatState & casts, int32_t cost)
{
	if(cost <= 0 || !casts.completedCasts.empty() || !enemy.hasBonusOfType(BonusType::ENEMY_FIRST_SPELL_COST))
		return 0;
	return static_cast<int32_t>(int64_t{cost} * std::max(0, enemy.valOfBonuses(BonusType::ENEMY_FIRST_SPELL_COST)) / 100);
}

int32_t firstSpellCost(const CGHeroInstance & hero, const WisdomCombatState & casts)
{
	return casts.completedCasts.empty() && hero.hasBonusOfType(BonusType::FIRST_SPELL_COST) ? hero.valOfBonuses(BonusType::FIRST_SPELL_COST) : 0;
}

bool castIsFree(const CGHeroInstance & hero, const spells::Spell & spell, const WisdomCombatState & casts)
{
	if(hero.hasBonusOfType(BonusType::FIRST_REPEATED_SPELL_FREE) && casts.priorCasts(spell.getId()) == 1
		&& std::ranges::none_of(casts.completedCasts, [](const auto & entry) { return entry.second > 1; }))
		return true;
	if(!hero.hasBonusOfType(BonusType::FIRST_SCHOOL_SPELL_FREE))
		return false;
	return std::ranges::any_of(hero.getSpellSchools(&spell), [&hero, &casts](const SpellSchool & school)
	{
		return hero.hasBonusOfType(BonusType::FIRST_SCHOOL_SPELL_FREE, BonusSubtypeID(school))
			&& std::ranges::none_of(casts.completedCasts, [&hero, &school](const auto & entry)
			{
				const auto * other = entry.first.toSpell();
				return other && vstd::contains(hero.getSpellSchools(other), school);
			});
	});
}

int32_t firstTimedSpellRounds(const CGHeroInstance & hero, const CSpell & spell, const CBattleInfoCallback & battle)
{
	const auto * casts = hero.hasBonusOfType(BonusType::FIRST_SPELL_DURATION) ? castsInBattle(hero, battle) : nullptr;
	if(!casts || !lastsRounds(hero, spell))
		return 0;
	const bool earlier = std::ranges::any_of(casts->completedCasts, [&hero](const auto & entry)
	{
		const auto * other = entry.first.toSpell();
		return other && lastsRounds(hero, *other);
	});
	return earlier ? 0 : hero.valOfBonuses(BonusType::FIRST_SPELL_DURATION);
}

int64_t receivedDamage(const spells::Caster * caster, const CSpell & spell, const IBonusBearer & target, int64_t damage)
{
	const auto * hero = caster ? caster->getHeroCaster() : nullptr;
	if(!hero || damage <= 0 || !spell.isMagical())
		return damage;
	int64_t percent = 0;
	if(target.hasBonusOfType(BonusType::HERO_SPELL_DAMAGE_RECEIVED))
		percent += target.valOfBonuses(BonusType::HERO_SPELL_DAMAGE_RECEIVED,
			BonusSubtypeID(BonusCustomSubtype::spellLevel(hero->getSpellLevel(&spell))));
	if(spell.isNegative() && firstHostileSpellWaits(target))
		percent -= target.valOfBonuses(BonusType::FIRST_HOSTILE_SPELL);
	if(percent == 0)
		return damage;
	const int64_t kept = std::max<int64_t>(0, 100 + percent);
	return damage / 100 * kept + damage % 100 * kept / 100;
}

bool firstHostileSpellWaits(const IBonusBearer & unit)
{
	static const CSelector spent = Selector::type()(BonusType::FIRST_HOSTILE_SPELL).And(Selector::sourceTypeSel(BonusSource::OTHER));
	return unit.hasBonusOfType(BonusType::FIRST_HOSTILE_SPELL) && !unit.hasBonus(spent);
}

Bonus firstHostileSpellSpent()
{
	return Bonus(BonusDuration::ONE_BATTLE, BonusType::FIRST_HOSTILE_SPELL, BonusSource::OTHER, 0, BonusSourceID());
}

bool softenHarm(const IBonusBearer & recipient, Bonus & effect)
{
	const auto before = std::pair{effect.val, effect.turnsRemain};
	const bool lasts = Bonus::NTurns(&effect) && effect.turnsRemain > 1;
	if(recipient.hasBonusOfType(BonusType::SPELL_SLOW_REDUCTION))
	{
		if(effect.type == BonusType::STACKS_SPEED && effect.val < 0)
			effect.val = effect.val * (100 - std::clamp(recipient.valOfBonuses(BonusType::SPELL_SLOW_REDUCTION), 0, 100)) / 100;
		if(effect.type == BonusType::BIND_EFFECT && lasts)
			--effect.turnsRemain;
	}
	if(lasts && firstHostileSpellWaits(recipient))
	{
		const int kept = 100 - std::clamp(recipient.valOfBonuses(BonusType::FIRST_HOSTILE_SPELL), 0, 100);
		effect.turnsRemain = static_cast<int16_t>(std::max(1, effect.turnsRemain * kept / 100));
	}
	return before != std::pair{effect.val, effect.turnsRemain};
}

int32_t onceInBattleFromLevel(const CGHeroInstance & hero)
{
	return hero.hasBonusOfType(BonusType::SPELL_LEVEL_ONCE_PER_BATTLE)
		? std::max(1, hero.valOfBonuses(BonusType::SPELL_LEVEL_ONCE_PER_BATTLE)) : 0;
}

bool castAlready(const CGHeroInstance & hero, const spells::Spell & spell, const CBattleInfoCallback & battle)
{
	const int32_t fromLevel = onceInBattleFromLevel(hero);
	const auto * casts = fromLevel > 0 ? castsInBattle(hero, battle) : nullptr;
	return casts && battle.battleGetSpellLevel(spell.getId()) >= fromLevel && casts->priorCasts(spell.getId()) > 0;
}
}
