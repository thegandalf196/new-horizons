/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemSpellRules.h"

#include "CSpell.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsSpellcraft.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/WisdomCombatState.h"
#include "../bonuses/BonusCustomTypes.h"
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

int32_t spellPower(const CGHeroInstance & hero, const spells::Spell & spell, int32_t ownSpellPower)
{
	int64_t result = ownSpellPower;
	if(hero.hasBonusOfType(BonusType::SCHOOL_SPELL_POWER))
		result += forSchoolOrAll(hero, spell, BonusType::SCHOOL_SPELL_POWER);
	if(hero.hasBonusOfType(BonusType::HERO_SPELL_POWER_PERCENTAGE))
		result = result * std::max(0, 100 + hero.valOfBonuses(BonusType::HERO_SPELL_POWER_PERCENTAGE)) / 100;
	return static_cast<int32_t>(std::clamp<int64_t>(result, 0, std::numeric_limits<int32_t>::max()));
}

int32_t shareOfCost(const CGHeroInstance & hero, const spells::Spell & spell, int32_t cost)
{
	if(cost <= 0 || !hero.hasBonusOfType(BonusType::SPELL_COST_PERCENTAGE))
		return cost;
	const int64_t percent = std::max(0, 100 + forSchoolOrAll(hero, spell, BonusType::SPELL_COST_PERCENTAGE));
	return static_cast<int32_t>(std::max<int64_t>(1, (cost * percent + 99) / 100));
}

int32_t addedByEnemy(const CGHeroInstance & enemy, int32_t spellLevel)
{
	if(spellLevel <= 0 || !enemy.hasBonusOfType(BonusType::ENEMY_SPELL_COST))
		return 0;
	return std::max(0, enemy.valOfBonuses(BonusType::ENEMY_SPELL_COST, BonusSubtypeID(BonusCustomSubtype::spellLevel(spellLevel))));
}

bool repeatedCastIsFree(const CGHeroInstance & hero, const spells::Spell & spell, const WisdomCombatState & casts)
{
	return hero.hasBonusOfType(BonusType::FIRST_REPEATED_SPELL_FREE) && casts.priorCasts(spell.getId()) == 1
		&& std::ranges::none_of(casts.completedCasts, [](const auto & entry) { return entry.second > 1; });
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
	if(!hero || damage <= 0 || !spell.isMagical() || !target.hasBonusOfType(BonusType::HERO_SPELL_DAMAGE_RECEIVED))
		return damage;
	const int64_t percent = target.valOfBonuses(BonusType::HERO_SPELL_DAMAGE_RECEIVED,
		BonusSubtypeID(BonusCustomSubtype::spellLevel(hero->getSpellLevel(&spell))));
	const int64_t kept = std::max<int64_t>(0, 100 + percent);
	return damage / 100 * kept + damage % 100 * kept / 100;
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
