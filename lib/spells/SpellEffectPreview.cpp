/*
 * SpellEffectPreview.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "SpellDamageBonuses.h"
#include "../battle/NewHorizonsCartEffects.h"
#include "SpellEffectPreview.h"
#include "HeroSpellCastContext.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsShadowMagnitudes.h"
#include "NewHorizonsMetamagicEffects.h"
#include "../battle/MetamagicDoubleCast.h"
#include "NewHorizonsWisdom.h"
#include "NewHorizonsCureHealing.h"
#include "NewHorizonsBlink.h"
#include "TimedSpellEffectPreview.h"
#include "AfflictionSpellEffectPreview.h"
#include "DirectSpellEffectPreview.h"
#include "UtilityActionSpellEffectPreview.h"
#include "KnownUtilitySpellEffectPreview.h"
#include "NewHorizonsTimedUtility.h"
#include "StormSpellEffectPreview.h"
#include "NewHorizonsSpellAvailability.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../entities/hero/NewHorizonsSchoolSpellcraft.h"
#include "../entities/hero/NewHorizonsHerbalSurgeon.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/HeroAttributeScale.h"
#include "../entities/hero/HardLeadershipAdmission.h"

namespace newHorizonsMagic
{
namespace
{
constexpr auto UNIT = "new-horizons.spellbook.unit.number";
SpellEffectPreview quantity(const std::string & label, int64_t value, int32_t scale = 1)
{
	return {"new-horizons.spellbook.effect." + label, "new-horizons.spellbook.effect." + label + ".short",
		SpellEffectPreview::Quantity{value, scale, UNIT}, {}, "new-horizons.spellbook.targetUnknown"};
}
void adjustFactionDamagePreview(SpellEffectPreview & result, const CGHeroInstance & hero,
	const CSpell & spell, const JsonNode & rules)
{
	constexpr std::string_view prefix = "new-horizons.spellbook.effect.";
	if(!result.labelKey.starts_with(prefix)) return;
	const auto label = std::string_view(result.labelKey).substr(prefix.size());
	// These are numeric damage readouts, not certification of a native effect.
	// Do not multiply status strength, duration, secondary counts or healing.
	if(newHorizonsSpellDamage::bonusesAdd(rules))
	{
		// The damage already holds this bonus as one of a sum; the healing of Nature's Wrath still takes it here.
		if(label == "naturesWrath" && result.secondary)
			result.secondary->value = newHorizonsMetamagic::factionSpellDamagePreview(result.secondary->value, hero, spell, rules);
		return;
	}
	static const std::set<std::string_view> primaryDamage{"damage", "lifeDrain", "poison", "plague", "hex",
		"storm", "naturesWrath", "pandemonium", "implosion", "vines", "holyWrath", "handOfFate",
		"soulReaper", "earthquakeField", "mines"};
	static const std::set<std::string_view> secondaryDamage{"storm", "naturesWrath", "holyWrath", "soulReaper"};
	if(result.primary && primaryDamage.contains(label))
		result.primary->value = newHorizonsMetamagic::factionSpellDamagePreview(result.primary->value, hero, spell, rules);
	if(result.secondary && secondaryDamage.contains(label))
		result.secondary->value = newHorizonsMetamagic::factionSpellDamagePreview(result.secondary->value, hero, spell, rules);
}
// BaseMechanics captures Bless duration before follow-up raw-power bonuses.
int initialSpellPower(const CGHeroInstance & hero, const CSpell & spell, const CBattleInfoCallback * callback)
{
	const int power = std::max(0, hero.getEffectPower(&spell));
	return power + (callback ? heroAttributes::rating(hero, brimstoneSpellPowerBonus(hero, *callback)
		+ metamagicDoubleCast::crescendoSpellPower(hero, *callback)
		+ newHorizonsCartEffects::reliquarySpellPower(*callback, hero)) : 0);
}



void adjustTargetFreePreview(SpellEffectPreview & result, const CGHeroInstance & hero,
	const CSpell & spell, const CBattleInfoCallback * callback)
{
	const auto * battle = callback ? callback->getBattle() : nullptr;
	auto cast = newHorizonsMetamagic::captureHeroCastProfile(&hero, battle, true, spell.getId());
	if(!battle)
		cast.perks.wisdomEffectivenessBonus = (newHorizonsWisdom::archmagePenetrationPercent(
			&hero, hero.getMagicRules(), spell.getId()) ? 20 : 0)
			+ newHorizonsWisdom::constantEffectivenessPercent(hero, spell.getId());
	const auto & key = spell.getJsonKey();
	const bool summon = key == "new-horizons:summonTrolls" || key == "new-horizons:elementalConvergence"
		|| key == "new-horizons:summonLivingArmor";
	const bool obstacle = key == "new-horizons:verdantPrison" || key == "new-horizons:transfigureMatter";
	if((summon || obstacle) && result.primary)
		result.primary->value = newHorizonsMetamagic::outgoingMagnitude(result.primary->value, &cast, nullptr);
	if(obstacle && result.secondary)
		result.secondary->value = newHorizonsMetamagic::outgoingMagnitude(result.secondary->value, &cast, nullptr);
	if(key == "new-horizons:summonLivingArmor" && result.primary)
	{
		const auto & rules = battle ? battle->getMagicRules() : hero.getMagicRules();
		const auto ordinary = durationWithCastExtensions(rules["spells"][key]["livingArmor"]["duration"].Integer(),
			heroCastExtraRounds(hero, spell, callback),
			false);
		result.secondary = SpellEffectPreview::Quantity{
			newHorizonsMetamagic::outgoingDuration(ordinary, &cast, nullptr), 1, UNIT};
	}
	if(spell.getId() == SpellID::EARTHQUAKE && result.secondary)
	{
		const auto & rules = battle ? battle->getMagicRules() : hero.getMagicRules();
		const auto maximum = rules["spells"][key]["earthquake"]["maxSections"].Integer();
		result.secondary->value = std::min<int64_t>(maximum,
			newHorizonsMetamagic::outgoingMagnitude(result.secondary->value, &cast, nullptr));
		if(result.labelKey == "new-horizons.spellbook.effect.earthquakeSiege" && result.primary)
			result.primary->value = newHorizonsMetamagic::outgoingMagnitude(result.primary->value, &cast, nullptr);
	}
}

}

static SpellEffectPreview resolveSpellEffectPreview(const CGHeroInstance & hero, const CSpell & spell,
	const CBattleInfoCallback * callback)
{
	const auto * battle = callback ? callback->getBattle() : nullptr;
	const auto & rules = battle ? battle->getMagicRules() : hero.getMagicRules();
	if(rulesActive(rules) && !spellAllowedBySavedRoster(rules, spell.getId()))
		return {};
	const auto context = callback ? heroSpellCastContext(hero, spell, *callback) : HeroSpellCastContext{};
	const int durationPower = initialSpellPower(hero, spell, callback);
	int power = durationPower;
	const bool v3 = rulesActive(rules) && rules["rulesetVersion"].Integer() >= SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION;
	if(!v3 && hasStormcallerPerk(&hero, &spell))
		power = power * 115 / 100;
	const auto captured = newHorizonsHeroes::captureSpellcraftContext(rules, &hero, spell.getId(), true);
	const auto multiplied = [&](newHorizonsHeroes::SpellcraftComponent component)
	{
		const int ordinary = captured.factors
			? newHorizonsHeroes::composeSpellcraftCoefficient(*captured.factors, component, context.componentBonusPercent())
			: ordinarySpellPowerCoefficientBasisPoints(rules, &hero, spell.getId(), context.componentBonusPercent());
		return static_cast<int>(static_cast<int64_t>(ordinary) * (10000 + context.kindling) / 10000);
	};
	const bool bonusesAdd = newHorizonsSpellDamage::bonusesAdd(rules);
	const auto coefficient = [&](newHorizonsHeroes::SpellcraftComponent component)
	{
		return bonusesAdd ? addedDamageCoefficientBasisPoints(rules, &hero, spell.getId(), captured.factors, component,
			context.addedBasisPoints()) : multiplied(component);
	};
	const int numerical = multiplied(newHorizonsHeroes::SpellcraftComponent::NUMERICAL);
	const PreviewDamageCoefficients other{coefficient(newHorizonsHeroes::SpellcraftComponent::NUMERICAL),
		multiplied(newHorizonsHeroes::SpellcraftComponent::DIRECT_DAMAGE)};
	const int empower = empowerSpellBonusPercent(rules, &hero, spell.getId());
	if(v3 && hasTimedSpellEffectPreview(spell, rules))
		return timedSpellEffectPreview(hero, spell, callback,
			spellVariantBase(rules, spell.getId()) == SpellID::BLESS ? durationPower : power,
			numerical, empower);
	if(v3 && (spell.getJsonKey() == "new-horizons:hexOfPain" || spell.getJsonKey() == "new-horizons:plague"))
		return afflictionSpellEffectPreview(hero, spell, rules, power,
			coefficient(newHorizonsHeroes::SpellcraftComponent::DAMAGE), empower);
	if(v3 && spell.getJsonKey() == STORM_OF_DAGGERS_SPELL)
		return stormSpellEffectPreview(hero, spell, rules, power,
			coefficient(newHorizonsHeroes::SpellcraftComponent::DIRECT_DAMAGE), empower);
	if(v3 && isLandMine(spell.getId()))
	{
		auto result = directSpellEffectPreview(hero, spell, rules, power,
			coefficient(newHorizonsHeroes::SpellcraftComponent::DIRECT_DAMAGE), empower, numerical, other, callback);
		result.secondary = SpellEffectPreview::Quantity{landMineCountForHero(power, numerical, &hero), 1, UNIT};
		result.labelKey = "new-horizons.spellbook.effect.mines";
		result.compactLabelKey = "new-horizons.spellbook.effect.mines.short";
		result.qualificationKey = "new-horizons.spellbook.minePlacement";
		return result;
	}
	if(v3)
		if(const auto known = knownUtilitySpellEffectPreview(hero, spell, callback, rules, power, numerical, empower, context.componentBonusPercent()))
			return *known;
	if(cureEnabled(rules, spell.getId()))
		return quantity("healing", hero.getSpellBonus(&spell,
			cureHealingBudget(&hero, power, numerical, empower), nullptr));
	if(physicalPoisonEnabled(rules, spell.getId()))
	{
		auto result = quantity("poison", poisonDamage(rules, power, other.statusDamage, empower,
			poisonBaseBonusPercent(&hero), newHorizonsMetamagic::factionSpellDamagePreviewPercent(hero, spell, rules)));
		result.qualificationKey = "new-horizons.spellbook.poisonTicks";
		return result;
	}
	const auto baseID = spellVariantBase(rules, spell.getId());
	const auto * family = baseID.hasValue() ? baseID.toSpell() : &spell;
	if(v3 && family && family->getJsonKey() == NATURE_REGENERATION_SPELL)
	{
		const bool herbalist = hero.hasActivePerk(std::string(NATURE_MAGIC_SKILL), std::string(NATURE_HERBALIST));
		const int specialty = newHorizonsHeroes::herbalSurgeonRegenerationPercent(&hero);
		// The shared rate stores millionths of suffered surviving-creature damage.
		auto result = quantity("regeneration", regenerationRateMillionthsBasisPointsWithSpecialty(power, numerical,
			herbalist, empower, specialty), 10000);
		result.qualificationKey = "new-horizons.spellbook.regenerationRecovery";
		return result;
	}
	if(v3 && spell.getJsonKey() == newHorizonsBlink::SPELL_ID)
		return quantity("blink", newHorizonsBlink::radiusFor(power, numerical));
	if(v3 && spell.getJsonKey() == "new-horizons:sanctuary")
		return {"new-horizons.spellbook.effect.sanctuary", {}, {}, {}, {}};
	if(spell.getId() == SpellID::DISPEL)
		return {"new-horizons.spellbook.effect.dispel", {}, {}, {}, {}};
	if(const auto utility = utilityActionSpellEffectPreview(hero, spell, callback, rules, power, numerical, empower))
		return *utility;
	return directSpellEffectPreview(hero, spell, rules, power,
		coefficient(newHorizonsHeroes::SpellcraftComponent::DIRECT_DAMAGE), empower, numerical, other, callback);
}
void adjustHardLeadershipPreview(SpellEffectPreview & result, const CGHeroInstance & hero,
	const CSpell & spell, const JsonNode & rules)
{
	if(!newHorizonsHeroes::hardLeadership::active(hero))
		return;
	const auto & key = spell.getJsonKey();
	const auto & level0 = spell.getLevelInfo(0).battleEffects;
	const bool summon = key == "new-horizons:summonTrolls" || key == "new-horizons:elementalConvergence"
		|| key == "new-horizons:summonLivingArmor" || key == "new-horizons:transfigureMatter"
		|| (level0.isStruct() && level0.Struct().contains("summon"));
	if(summon)
	{
		const int32_t scale = hardLeadershipSummonSpellPercent(rules);
		if(scale != 100)
		{
			auto scalePool = [scale](int64_t value) {
				return std::max<int64_t>(value > 0 ? 1 : 0, value * scale / 100);
			};
			if(result.primary)
				result.primary->value = scalePool(result.primary->value);
			if(key == "new-horizons:transfigureMatter" && result.secondary)
				result.secondary->value = scalePool(result.secondary->value);
		}
		return;
	}
	constexpr std::string_view prefix = "new-horizons.spellbook.effect.";
	if(!result.labelKey.starts_with(prefix))
		return;
	const auto label = std::string_view(result.labelKey).substr(prefix.size());
	static const std::set<std::string_view> primaryDamage{"damage", "lifeDrain", "poison", "plague", "hex",
		"storm", "naturesWrath", "pandemonium", "implosion", "vines", "holyWrath", "handOfFate",
		"soulReaper", "earthquakeField", "mines"};
	static const std::set<std::string_view> secondaryDamage{"storm", "naturesWrath", "holyWrath", "soulReaper"};
	const int32_t scale = hardLeadershipDamageSpellPercent(rules);
	if(scale == 100)
		return;
	if(result.primary && primaryDamage.contains(label))
		result.primary->value = result.primary->value * scale / 100;
	if(result.secondary && secondaryDamage.contains(label))
		result.secondary->value = result.secondary->value * scale / 100;
}
SpellEffectPreview spellEffectPreview(const CGHeroInstance & hero, const CSpell & spell,
	const CBattleInfoCallback * callback)
{
	auto result = resolveSpellEffectPreview(hero, spell, callback);
	adjustTargetFreePreview(result, hero, spell, callback);
	const auto & rules = callback && callback->getBattle() ? callback->getBattle()->getMagicRules() : hero.getMagicRules();
	adjustFactionDamagePreview(result, hero, spell, rules);
	if(result.primary && spell.getJsonKey() == SHADOW_LIFE_DRAIN_SPELL
		&& !newHorizonsSpellDamage::bonusesAdd(rules))
		result.primary->value = lifeDrainDamageWithSpecialty(&hero, result.primary->value);
	adjustHardLeadershipPreview(result, hero, spell, rules);
	if(!result.compactLabelKey.empty())
		result.narrowLabelKey = result.compactLabelKey + ".narrow";
	return result;
}

}
