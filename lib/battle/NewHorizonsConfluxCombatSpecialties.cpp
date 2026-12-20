/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsConfluxCombatSpecialties.h"
#include "BattleAttackInfo.h"
#include "CBattleInfoCallback.h"
#include "Unit.h"
#include "resistance/ResistanceSources.h"
#include "../entities/hero/NewHorizonsConfluxSpecialties.h"
#include "../entities/hero/CHero.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../CCreatureHandler.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/Limiters.h"
#include "../nativeRules/NativeRulePilots.h"
#include <limits>
#include <set>
namespace newHorizonsConfluxCombat
{
namespace
{
bool confluxFamily(const battle::Unit & unit, const char * key)
{
	const CreatureID base(CreatureID::decode(key));
	return base.hasValue() && base.toCreature() && unit.unitType()
		&& (unit.creatureId() == base || base.toCreature()->isMyDirectOrIndirectUpgrade(unit.unitType()));
}
int stormHeraldDistance(const battle::Unit & from, const battle::Unit & unit)
{
	int distance = std::numeric_limits<int>::max();
	for(const auto origin : from.getHexes())
		for(const auto hex : unit.getHexes())
			distance = std::min<int>(distance, BattleHex::getDistance(origin, hex));
	return distance;
}
int grown(int base, int percent, int level)
{
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(),
		static_cast<int64_t>(base) * (100 + static_cast<int64_t>(std::max(1, level) - 1) * percent) / 100));
}
void familyBonus(std::vector<std::shared_ptr<Bonus>> & result, const CGHeroInstance & hero,
	const char * key, bool upgrades, BonusType type, int value, const char * name, BonusSubtypeID subtype = {},
	BonusLimitEffect range = BonusLimitEffect::NO_LIMIT)
{
	const CreatureID creature(CreatureID::decode(key));
	if(!creature.hasValue() || !creature.toCreature()) throw std::runtime_error("Missing Conflux specialty family");
	Bonus bonus(BonusDuration::PERMANENT, type, BonusSource::HERO_SPECIAL, value, BonusSourceID(hero.getHeroTypeID()), subtype);
	bonus.stacking = std::string("new-horizons:conflux:") + hero.getHeroType()->getJsonKey() + ":" + name;
	bonus.limiter = std::make_shared<CCreatureTypeLimiter>(*creature.toCreature(), upgrades);
	bonus.effectRange = range;
	result.push_back(nativeRules::prepareFamilySpecialtyBonus(bonus));
}
}
std::vector<std::shared_ptr<Bonus>> passiveBonuses(const CGHeroInstance & hero)
{
	std::vector<std::shared_ptr<Bonus>> result;
	if(const auto * rows = newHorizonsHeroes::confluxRules(&hero, "core:ciele"); rows && rows->avleesGift)
	{
		const auto & row = *rows->avleesGift;
		// Melee, Ranged and Magic Resistance from the engine's constants.
		const int protection = resistance::halfPointPerLevelBasisPoints(resistance::AVLEES_GIFT_BASE_BASIS_POINTS,
			hero.level, resistance::AVLEES_GIFT_CEILING_BASIS_POINTS);
		const int counters = std::min(row.maximumRetaliations, row.retaliations + static_cast<int>(hero.level) / row.levelsPerAdditionalRetaliation);
		familyBonus(result, hero, "core:pixie", true, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, protection, "physical");
		familyBonus(result, hero, "core:pixie", true, BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS, protection, "magical",
			BonusSubtypeID(SpellSchool::ANY));
		familyBonus(result, hero, "core:pixie", true, BonusType::ADDITIONAL_RETALIATION, counters, "retaliations");
		familyBonus(result, hero, "core:pixie", true, BonusType::STACKS_SPEED, row.speed, "speed");
	}
	if(const auto * rows = newHorizonsHeroes::confluxRules(&hero, "core:inteus"); rows && rows->childOfFlame)
	{
		const auto & row = *rows->childOfFlame;
		familyBonus(result, hero, "core:firebird", false, BonusType::REBIRTH, row.firebirdRebirthPercent, "firebirdRebirth");
		familyBonus(result, hero, "core:firebird", false, BonusType::CASTS, 1, "firebirdRebirthCharge");
		const auto bonus = std::min(row.maximumPhoenixBonusPercent, static_cast<int>(hero.level) * row.phoenixBonusPercentPerLevel);
		familyBonus(result, hero, "core:phoenix", false, BonusType::REBIRTH, bonus, "phoenixRebirth");
	}
	if(const auto * rows = newHorizonsHeroes::confluxRules(&hero, "core:aenain"); rows && rows->stormHerald
		&& rows->stormHerald->shots > 0)
	{
		// Historical Storm Herald made Air Elementals shooters that fight as
		// well in melee. Air Elementals now shoot natively with the same 12
		// shots, so the capture keeps any extra shots and raises their Melee
		// Attack to their Ranged Attack.
		const auto * air = CreatureID(CreatureID::AIR_ELEMENTAL).toCreature();
		const int nativeShots = air ? air->valOfBonuses(BonusType::SHOTS) : 0;
		if(rows->stormHerald->shots > nativeShots)
			familyBonus(result, hero, "core:airElemental", false, BonusType::SHOTS,
				rows->stormHerald->shots - nativeShots, "airAmmo");
		if(const int gap = air ? air->getBaseRangedAttack() - air->getBaseMeleeAttack() : 0; gap > 0)
			familyBonus(result, hero, "core:airElemental", false, BonusType::PRIMARY_SKILL, gap, "airMelee",
				BonusSubtypeID(PrimarySkill::ATTACK), BonusLimitEffect::ONLY_MELEE_FIGHT);
	}
	if(const auto * rows = newHorizonsHeroes::confluxRules(&hero, "core:erdamon"); rows && rows->earthshaper)
		familyBonus(result, hero, "core:earthElemental", true, BonusType::PHYSICAL_DEFENSE,
			grown(rows->earthshaper->defense, rows->earthshaper->percentOfBasePerLevel, hero.level), "defense");
	return result;
}
bool passiveBonusesScale(const CGHeroInstance & hero)
{
	if(const auto * rows = newHorizonsHeroes::confluxRules(&hero, "core:ciele"); rows && rows->avleesGift) return true;
	if(const auto * rows = newHorizonsHeroes::confluxRules(&hero, "core:inteus"); rows && rows->childOfFlame) return true;
	if(const auto * rows = newHorizonsHeroes::confluxRules(&hero, "core:erdamon"); rows && rows->earthshaper) return true;
	return false;
}
bool replacesGeneric(const CGHeroInstance * hero)
{
	if(const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:ciele"); rows && rows->avleesGift) return true;
	if(const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:inteus"); rows && rows->childOfFlame) return true;
	if(const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:aenain"); rows && rows->stormHerald) return true;
	return false;
}
int stormHeraldJumps(const CBattleInfoCallback & callback, const battle::Unit & unit)
{
	const auto * hero = callback.battleGetOwnerHero(&unit);
	const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:aenain");
	if(!rows || !rows->stormHerald || !confluxFamily(unit, "core:airElemental")) return 0;
	const auto & row = *rows->stormHerald;
	return std::min(row.maximumJumps, row.jumps + static_cast<int>(hero->level) / row.levelsPerAdditionalJump);
}
bool stormHeraldPreviewDamage(const CBattleInfoCallback & battle, const BattleAttackInfo & info,
	DamageEstimation & output)
{
	if(!info.attacker || !info.defender || info.attacker->getCount() <= 0 || !info.defender->alive()
		|| !info.shooting || info.retaliation || info.secondaryAttack || info.bracePreemptive
		|| info.preemptiveDamagePercent > 0 || info.cleaveDamagePercent > 0 || info.sampledBaseDamage != -1
		|| info.attacker->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK)
		|| stormHeraldJumps(battle, *info.attacker) <= 0)
		return false;
	// Authority and the AI bind one integer attacker-side roll before each target's defenses.
	// Leadership can make that base fractional; ordinary unbound estimates retain more precision.
	const auto range = battle.battleAttackBaseDamageRange(info);
	auto bound = info;
	bound.sampledBaseDamage = range.min;
	auto result = battle.calculateDmgRange(bound);
	if(range.min != range.max)
	{
		bound.sampledBaseDamage = range.max;
		const auto high = battle.calculateDmgRange(bound);
		result.damage.max = high.damage.max;
		result.kills.max = high.kills.max;
		result.damageBeforeDefense.max = high.damageBeforeDefense.max;
	}
	output = std::move(result);
	return true;
}
std::vector<const battle::Unit *> stormHeraldTargets(const CBattleInfoCallback & battle,
	const battle::Unit & source, const battle::Unit & primary, int jumps,
	const std::function<bool(const battle::Unit &)> & alive)
{
	std::vector<const battle::Unit *> result;
	std::set<uint32_t> hit{primary.unitId()};
	const battle::Unit * previous = &primary;
	for(int jump = 0; jump < jumps; ++jump)
	{
		const battle::Unit * selected = nullptr;
		int bestDistance = std::numeric_limits<int>::max();
		for(const auto * target : battle.battleGetAllUnits(false))
		{
			if(!target || !(alive ? alive(*target) : target->alive()) || target->isGhost() || target->isTurret() || target->isInvincible()
				|| hit.contains(target->unitId()) || battle.battleGetOwner(target) == battle.battleGetOwner(&source)) continue;
			const int distance = stormHeraldDistance(*previous, *target);
			if(!selected || std::pair{distance, target->unitId()} < std::pair{bestDistance, selected->unitId()})
			{
				selected = target;
				bestDistance = distance;
			}
		}
		if(!selected) break;
		hit.insert(selected->unitId());
		result.push_back(selected);
		previous = selected;
	}
	return result;
}
double damageMultiplier(const CBattleInfoCallback & callback, const BattleAttackInfo & attack)
{
	if(!attack.attacker || !attack.physicalDamage) return 1.0;
	const auto * hero = callback.battleGetOwnerHero(attack.attacker);
	if(const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:ciele");
		rows && rows->avleesGift && confluxFamily(*attack.attacker, "core:pixie"))
	{
		const auto & row = *rows->avleesGift;
		const double percent = static_cast<double>(row.damagePercent)
			* (100 + static_cast<int64_t>(std::max(1, static_cast<int>(hero->level)) - 1) * row.percentOfBasePerLevel) / 100;
		return 1 + percent / 100;
	}
	if(const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:thunar");
		rows && rows->stonecallerGrowth && attack.shooting && confluxFamily(*attack.attacker, "core:earthElemental"))
		return 1 + std::min(rows->stonecallerGrowth->maximumDamagePercent,
			static_cast<int>(hero->level) * rows->stonecallerGrowth->damagePercentPerLevel) / 100.0;
	return 1.0;
}
int earthshaperHealth(const CGHeroInstance * hero, int fallback)
{
	const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:erdamon");
	if(!rows || !rows->earthshaper) return fallback;
	return grown(rows->earthshaper->healthPercent, rows->earthshaper->percentOfBasePerLevel, hero->level);
}
int undertowDefense(const CGHeroInstance * hero, int fallback)
{
	const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:lacus");
	if(!rows || !rows->undertowGrowth) return fallback;
	return hero->level >= rows->undertowGrowth->increasedLevel
		? rows->undertowGrowth->increasedDefensePerHit : rows->undertowGrowth->defensePerHit;
}
int risingTideGrowth(const CGHeroInstance * hero, int fallback)
{
	const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:kalt");
	if(!rows || !rows->risingTideGrowth) return fallback;
	return rows->risingTideGrowth->creaturesPerRound + static_cast<int>(hero->level) / rows->risingTideGrowth->levelsPerAdditionalCreature;
}
int livingInfernoDamage(const CGHeroInstance * hero, int64_t baseDamage)
{
	const auto * rows = newHorizonsHeroes::confluxRules(hero, "core:fiur");
	if(!rows || !rows->livingInfernoGrowth) return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(), baseDamage));
	const auto steps = std::max(1, static_cast<int>(hero->level)) - 1;
	const auto multiplier = 100 + static_cast<int64_t>(steps) * rows->livingInfernoGrowth->percentOfBasePerLevel;
	const auto cappedBase = std::min<int64_t>(std::numeric_limits<int64_t>::max() / multiplier, baseDamage);
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(), cappedBase * multiplier / 100));
}
}
