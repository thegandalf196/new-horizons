/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include <limits>
#include "NewHorizonsFortressSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsLevelScaledRows.h"
#include "CHero.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/BonusParameters.h"
#include "../../bonuses/Limiters.h"
#include "../../nativeRules/NativeRulePilots.h"
#include "../../CCreatureHandler.h"
#include "../../bonuses/BonusSerializationContext.h"
#include "../../battle/NewHorizonsAttackControllers.h"
#include "../../battle/Unit.h"
#include "../../battle/BeastAbility.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../nativeRules/CompiledDevelopmentRules.h"
namespace newHorizonsHeroes
{
namespace
{
void fortressScalar(const JsonNode & row, const char * key, const char * field, int maximum)
{
	if(!row.Struct().contains(key)) return;
	detail::fields(row[key], {field});
	detail::require(detail::integer(row[key][field], 1, maximum), key);
}
void fortressScaled(const JsonNode & row, const char * key, const char * base, const char * growth, const char * cap, int limit)
{
	if(!row.Struct().contains(key)) return;
	detail::fields(row[key], {base, growth, cap});
	detail::requireScaledRow(row[key], base, growth, cap, limit, key);
}
}
void validateFortressSpecialtyRows(const JsonNode & row)
{
	if(row.Struct().contains("fortressLevelScaling"))
	{
		detail::fields(row["fortressLevelScaling"], {"enabled"});
		detail::require(row["fortressLevelScaling"]["enabled"].isBool() && row["fortressLevelScaling"]["enabled"].Bool(), "Fortress level scaling");
	}
	fortressScalar(row, "marshSharpshooter", "damagePercent", 100);
	fortressScalar(row, "holdout", "protectionBonusPermille", 1000);
	fortressScaled(row, "stoneGaze", "chanceBonusBasisPoints", "chanceBonusBasisPointsPerLevel", "maximumChanceBonusBasisPoints", 10000);
	if(row.Struct().contains("witheringHex"))
	{
		const auto & child = row["witheringHex"];
		detail::fields(child, {"damagePercent", "damagePercentPerLevel", "maximumDamagePercent"});
		detail::require(detail::integer(child["damagePercent"], 0, 100)
			&& detail::integer(child["damagePercentPerLevel"], 0, 100)
			&& detail::integer(child["maximumDamagePercent"], 1, 100)
			&& child["maximumDamagePercent"].Integer() >= child["damagePercent"].Integer(), "Withering Hex");
	}
	fortressScaled(row, "hydraKeeper", "healBasisPoints", "healBasisPointsPerLevel", "maximumHealBasisPoints", 10000);
	fortressScaled(row, "mending", "lossRestorePermille", "lossRestorePermillePerLevel", "maximumLossRestorePermille", 1000);
	if(row.Struct().contains("windWitch"))
	{
		const auto & child = row["windWitch"];
		detail::fields(child, {"speed", "increasedSpeed", "increasedFromLevel", "seaMovementPercent"});
		for(const auto * field : {"speed", "increasedSpeed", "increasedFromLevel", "seaMovementPercent"})
			detail::require(detail::integer(child[field], 1, 100), "Wind Witch");
	}
	if(row.Struct().contains("diligentStudent"))
	{
		const auto & child = row["diligentStudent"];
		detail::fields(child, {"knowledgePerLevel", "increasedKnowledgePerLevel", "increasedFromLevel"});
		for(const auto * field : {"knowledgePerLevel", "increasedKnowledgePerLevel", "increasedFromLevel"})
			detail::require(detail::integer(child[field], 1, 100), "Diligent Student");
	}
}
FortressSpecialtyRules fortressSpecialtyRules(const JsonNode & development)
{
	FortressSpecialtyRules result;
	if(!usesRules(development) || !development.Struct().contains("revisedSpecialties")) return result;
	const auto & row = development["revisedSpecialties"];
	validateFortressSpecialtyRows(row);
	result.levelScaling = row.Struct().contains("fortressLevelScaling");
	if(row.Struct().contains("marshSharpshooter")) result.marshSharpshooter = row["marshSharpshooter"]["damagePercent"].Integer();
	if(row.Struct().contains("holdout")) result.holdout = row["holdout"]["protectionBonusPermille"].Integer();
	if(row.Struct().contains("stoneGaze")) result.stoneGaze = detail::scaledRow(row["stoneGaze"], "chanceBonusBasisPoints", "chanceBonusBasisPointsPerLevel", "maximumChanceBonusBasisPoints");
	if(row.Struct().contains("witheringHex")) result.witheringHex = detail::scaledRow(row["witheringHex"], "damagePercent", "damagePercentPerLevel", "maximumDamagePercent");
	if(row.Struct().contains("hydraKeeper")) result.hydraKeeper = detail::scaledRow(row["hydraKeeper"], "healBasisPoints", "healBasisPointsPerLevel", "maximumHealBasisPoints");
	if(row.Struct().contains("mending")) result.mending = detail::scaledRow(row["mending"], "lossRestorePermille", "lossRestorePermillePerLevel", "maximumLossRestorePermille");
	if(row.Struct().contains("windWitch"))
	{
		const auto & child = row["windWitch"];
		result.windWitch = WindWitchRules{static_cast<int>(child["speed"].Integer()), static_cast<int>(child["increasedSpeed"].Integer()), static_cast<int>(child["increasedFromLevel"].Integer()), static_cast<int>(child["seaMovementPercent"].Integer())};
	}
	if(row.Struct().contains("diligentStudent"))
	{
		const auto & child = row["diligentStudent"];
		result.diligentStudent = DiligentStudentRules{static_cast<int>(child["knowledgePerLevel"].Integer()), static_cast<int>(child["increasedKnowledgePerLevel"].Integer()), static_cast<int>(child["increasedFromLevel"].Integer())};
	}
	return result;
}
const FortressSpecialtyRules * fortressRules(const CGHeroInstance * hero, const char * key)
{
	return hero && hero->getHeroType() && hero->getHeroType()->getJsonKey() == key && hero->compiledDevelopment()
		? &hero->compiledDevelopment()->fortressSpecialties : nullptr;
}
bool fortressSpecialtyRetiresHistorical(const CGHeroInstance & hero)
{
	const auto * rules = hero.compiledDevelopment() ? &hero.compiledDevelopment()->fortressSpecialties : nullptr;
	if(!rules || !hero.getHeroType()) return false;
	const auto key = hero.getHeroType()->getJsonKey();
	return (key == "core:tazar" && rules->holdout) || (key == "core:alkin" && rules->stoneGaze)
		|| (key == "core:mirlanda" && rules->witheringHex) || (key == "core:merist" && rules->hydraKeeper)
		|| (key == "core:voy" && rules->windWitch) || (key == "core:verdish" && rules->mending)
		|| (key == "core:tiva" && rules->diligentStudent);
}
int holdoutResistanceBasisPoints(const CGHeroInstance * hero)
{
	const auto * rules = fortressRules(hero, "core:tazar");
	if(!rules || !rules->holdout) return 0;
	return std::min(HOLDOUT_MAX_BASIS_POINTS, 500 + 100 * (std::max(1, int(hero->level)) / 4));
}
void validateFortressBonusSerialization(const Bonus & bonus, BonusSerializationContext context)
{
	const bool scaledVenom = bonus.stacking == "new-horizons:broghild:scaledVenom";
	const bool scaledCripple = newHorizonsAttackControllers::isCripple(&bonus)
		&& bonus.type == BonusType::STACKS_MOVEMENT_RANGE && bonus.val < -3;
	if((scaledVenom || scaledCripple) && !context.fortressSpecialtiesSupported)
		throw std::runtime_error("Fortress specialty effect requires format1173");
}
bool fortressLevelScaling(const CGHeroInstance * hero)
{
	return hero && hero->compiledDevelopment() && hero->compiledDevelopment()->fortressSpecialties.levelScaling;
}
std::vector<std::shared_ptr<Bonus>> stoneGazeBaseCreatureBonuses(const CGHeroInstance & hero)
{
	const auto * rules = fortressRules(&hero, "core:alkin");
	if(!rules || !rules->stoneGaze)
		return {};
	const auto family = CreatureID(CreatureID::decode("core:gorgon"));
	Bonus bonus(BonusDuration::PERMANENT, BonusType::COMBAT_EVENT_TRIGGER, BonusSource::HERO_SPECIAL,
		0, BonusSourceID(hero.getHeroTypeID()), BonusSubtypeID(ScriptID(ScriptID::decode("core:deathStare"))));
	bonus.stacking = "new-horizons:fortress-specialty:stone-gaze";
	// Mighty Gorgons already own the native 10% event. The base form receives
	// only this zero-base event so its chance is exactly Alkin's captured rider.
	bonus.limiter = std::make_shared<CCreatureTypeLimiter>(*family.toCreature(), false);
	JsonNode parameters;
	parameters["situation"].String() = "melee";
	bonus.parameters = std::make_shared<BonusParameters>(parameters);
	return {nativeRules::prepareFamilySpecialtyBonus(bonus)};
}
void installFortressSpecialtyBonuses(CGHeroInstance & hero)
{
	static const std::string marker = "new-horizons:fortress-specialty:hydra-keeper-immortal-flesh";
	hero.removeBonuses(CSelector([](const Bonus * existing) { return existing && existing->stacking == marker; }));
	const auto * rules = fortressRules(&hero, "core:merist");
	if(!rules || !rules->hydraKeeper)
		return;
	auto flesh = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::BEAST_ABILITY, BonusSource::HERO_SPECIAL,
		100, BonusSourceID(hero.getHeroTypeID()), beastAbility::subtypeFor(beastAbility::Ability::IMMORTAL_FLESH));
	flesh->stacking = marker;
	auto rank = std::make_shared<HasAnotherBonusLimiter>(BonusType::BEAST_ABILITY,
		beastAbility::subtypeFor(beastAbility::Ability::SKILL_RANK));
	rank->minValue = HYDRA_KEEPER_IMMORTAL_FLESH_RANK;
	const auto hydra = CreatureID(CreatureID::decode("core:hydra"));
	flesh->limiter = std::make_shared<AllOfLimiter>(std::vector<TLimiterPtr>{
		std::make_shared<CCreatureTypeLimiter>(*hydra.toCreature(), true), rank});
	hero.addNewBonus(flesh);
}
int stoneGazeBonusBasisPoints(const CGHeroInstance * hero)
{
	const auto * rules = fortressRules(hero, "core:alkin");
	return rules && rules->stoneGaze ? rules->stoneGaze->at(hero->level) : 0;
}
int deathStareChanceBasisPoints(const battle::Unit & actor, const CGHeroInstance * hero, int basePercent)
{
	const auto gorgon = CreatureID(CreatureID::decode("core:gorgon"));
	const bool family = actor.creatureId() == gorgon
		|| (actor.unitType() && gorgon.toCreature()->isMyDirectOrIndirectUpgrade(actor.unitType()));
	const int extra = family ? stoneGazeBonusBasisPoints(hero) : 0;
	if(extra <= 0)
		return actor.favorableCreatureAbilityChanceBasisPoints(basePercent);
	const int total = std::min(10000, basePercent * 100 + extra);
	const int multiplier = actor.hasBonusOfType(BonusType::FAVORABLE_CREATURE_CHANCE_MULTIPLIER_BASIS_POINTS)
		? std::clamp(actor.valOfBonuses(BonusType::FAVORABLE_CREATURE_CHANCE_MULTIPLIER_BASIS_POINTS), 0, 10000) : 10000;
	return total >= 10000 ? 10000 : total * multiplier / 10000;
}
int marshSharpshooterDamageBasisPoints(const CGHeroInstance * hero)
{
	const auto * rules = fortressRules(hero, "core:wystan");
	if(!rules || !rules->marshSharpshooter) return 0;
	const int64_t steps = std::max(1, int(hero->level)) - 1;
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(),
		*rules->marshSharpshooter * (100 + 3 * steps)));
}
int marshSharpshooterDamagePercent(const CGHeroInstance * hero)
{
	return marshSharpshooterDamageBasisPoints(hero) / 100;

}
}
