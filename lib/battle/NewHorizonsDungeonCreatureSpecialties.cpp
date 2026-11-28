/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsDungeonCreatureSpecialties.h"
#include "CBattleInfoCallback.h"
#include "Unit.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../entities/hero/CHero.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../CCreatureHandler.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"
#include "../bonuses/Limiters.h"
#include "../nativeRules/NativeRulePilots.h"
namespace newHorizonsDungeonCreatures
{
namespace
{
constexpr auto meleeIdentity = "new-horizons:mutatedBrood:melee";
bool beholderFamily(const battle::Unit & unit)
{
	const CreatureID base(CreatureID::decode("core:beholder"));
	return unit.unitType() && base.hasValue() && base.toCreature()
		&& (unit.creatureId() == base || base.toCreature()->isMyDirectOrIndirectUpgrade(unit.unitType()));
}
}
std::vector<std::shared_ptr<Bonus>> mutatedBroodBonuses(const CGHeroInstance & hero)
{
	const auto * rows = newHorizonsHeroes::dungeonRules(&hero, "core:ajit");
	if(!rows || !rows->mutatedBrood) return {};
	const auto & row = *rows->mutatedBrood;
	const auto value = static_cast<int>(std::min<int64_t>(row.maximumAttackDefense,
		static_cast<int64_t>(row.attackDefense) + std::max(1, static_cast<int>(hero.level)) / row.levelsPerAdditionalPoint));
	const CreatureID family(CreatureID::decode("core:beholder"));
	if(!family.hasValue() || !family.toCreature()) throw std::runtime_error("Mutated Brood creature is missing");
	std::vector<std::shared_ptr<Bonus>> result;
	const auto add = [&](BonusType type, int amount, const char * identity, BonusSubtypeID subtype = {})
	{
		Bonus bonus(BonusDuration::PERMANENT, type, BonusSource::HERO_SPECIAL, amount, BonusSourceID(hero.getHeroTypeID()), subtype);
		bonus.stacking = identity;
		bonus.limiter = std::make_shared<CCreatureTypeLimiter>(*family.toCreature(), true);
		result.push_back(nativeRules::prepareFamilySpecialtyBonus(bonus));
	};
	add(BonusType::CANNOT_SHOOT, 1, meleeIdentity);
	add(BonusType::FLYING, 1, "new-horizons:mutatedBrood:flying");
	add(BonusType::LONG_REACH, row.reach, "new-horizons:mutatedBrood:reach");
	add(BonusType::PRIMARY_SKILL, value, "new-horizons:mutatedBrood:attack", BonusSubtypeID(PrimarySkill::ATTACK));
	add(BonusType::PRIMARY_SKILL, value, "new-horizons:mutatedBrood:defense", BonusSubtypeID(PrimarySkill::DEFENSE));
	return result;
}
bool mutatedBrood(const CBattleInfoCallback & callback, const battle::Unit & unit)
{
	const auto * hero = callback.battleGetOwnerHero(&unit);
	const auto * rows = newHorizonsHeroes::dungeonRules(hero, "core:ajit");
	return rows && rows->mutatedBrood && beholderFamily(unit);
}
bool mutatedBrood(const battle::Unit & unit)
{
	// Only proven raw-type absence skips the exact family/provenance query.
	if(!unit.mayHaveBonusType(BonusType::CANNOT_SHOOT)) return false;
	return beholderFamily(unit) && unit.hasBonus(CSelector([](const Bonus * bonus)
	{
		return bonus && bonus->type == BonusType::CANNOT_SHOOT && bonus->source == BonusSource::HERO_SPECIAL
			&& bonus->sid == BonusSourceID(HeroTypeID(HeroTypeID::decode("core:ajit")))
			&& bonus->stacking == meleeIdentity && bonus->val == 1;
	}));
}
int toxicStingChance(const CGHeroInstance * hero)
{
	const auto * rows = newHorizonsHeroes::dungeonRules(hero, "core:synca");
	if(!rows || !rows->toxicSting) return -1;
	const auto & row = *rows->toxicSting;
	return static_cast<int>(std::min<int64_t>(row.maximumChancePercent, static_cast<int64_t>(row.baseChancePercent)
		+ static_cast<int64_t>(std::max(1, static_cast<int>(hero->level)) - 1) * row.chancePercentPerLevel));
}
}
