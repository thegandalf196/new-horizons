/*
 * NewHorizonsSchoolSpellcraft.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "NewHorizonsDungeonSpecialties.h"
#include "NewHorizonsConfluxSpellSpecialties.h"
#include "NewHorizonsSchoolSpellcraft.h"
#include "NewHorizonsZubinSpellcraft.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsRuleValidation.h"
#include "NewHorizonsCastleSpecialties.h"
#include "NewHorizonsAcademySpecialties.h"
#include "CHero.h"
#include "CHeroHandler.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../spells/CSpell.h"
#include "../../spells/NewHorizonsMagic.h"
#include "../../spells/NewHorizonsMagicInternal.h"
#include "../../spells/NewHorizonsSpellAvailability.h"
#include <array>

namespace newHorizonsHeroes
{
namespace
{
constexpr std::array<std::string_view, 4> keys{"overcaster", "darkSavant", "primalFormula", "mireHexer"};
constexpr std::array<std::string_view, 4> identities{"core:zydar", "core:sandro", "core:gird", "core:styg"};
constexpr std::array<std::array<std::string_view, 2>, 4> pairs{{
	{"new-horizons:chaos", "new-horizons:havoc"}, {"new-horizons:shadow", "new-horizons:sorcery"},
	{"new-horizons:chaos", "new-horizons:nature"}, {"new-horizons:nature", "new-horizons:shadow"}}};

bool commonSavedHeroSpell(const JsonNode & magic, SpellID spell)
{
	return newHorizonsMagic::rulesActive(magic)
		&& magic["rulesetVersion"].Integer() == newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		&& spell.hasValue() && spell.toSpell() && spell.toSpell()->isCommonHeroSpell()
		&& newHorizonsMagic::spellAllowedBySavedRoster(magic, spell)
		&& !newHorizonsMagic::isAdventureSpell(magic, spell);
}

/// Cuthbert's Pariah: his Shadow spells' whole Spell Power term is multiplied by
/// 1 + the captured level percentage (x2 at most). Fixed bases are unaffected.
SpellcraftCastContext capturePariahContext(const JsonNode & magic, const CGHeroInstance * hero,
	SpellID spell, SpellcraftCastContext result)
{
	const int bonus = pariahShadowPowerPercent(hero);
	if(bonus <= 0 || !commonSavedHeroSpell(magic, spell))
		return result;
	const auto & schools = magic["spells"][spell.toSpell()->getJsonKey()]["schools"].Vector();
	if(std::ranges::none_of(schools, [](const JsonNode & school) { return school.String() == "new-horizons:shadow"; }))
		return result;
	SpellcraftSpecialtyFactors factors;
	factors.schoolPercent = newHorizonsMagic::spellPowerCoefficientPercent(magic, hero, spell);
	factors.ordinaryEfficiencyPercent = newHorizonsMagic::spellcraftEfficiencyPercent(
		magic, newHorizonsMagic::detail::registeredSpellcraftRank(hero));
	factors.enhancedEfficiencyBasisPoints = factors.ordinaryEfficiencyPercent * (100 + bonus);
	factors.specialtyBonusBasisPoints = 100 * bonus;
	factors.scope = SpellcraftSpecialtyScope::NUMERICAL;
	result.factors = factors;
	return result;
}

/// Solmyr's Storm Lord (his lightning spells' damage term) and Astral's Practice Makes
/// Perfect (every numerical term of a practiced spell) scale the Spell Power term like Pariah.
SpellcraftCastContext captureScaledSpellcraftContext(const JsonNode & magic, const CGHeroInstance * hero,
	SpellID spell, int bonus, bool damageOnly, SpellcraftCastContext result)
{
	if(bonus <= 0 || !commonSavedHeroSpell(magic, spell))
		return result;
	SpellcraftSpecialtyFactors factors;
	factors.schoolPercent = newHorizonsMagic::spellPowerCoefficientPercent(magic, hero, spell);
	factors.ordinaryEfficiencyPercent = newHorizonsMagic::spellcraftEfficiencyPercent(
		magic, newHorizonsMagic::detail::registeredSpellcraftRank(hero));
	factors.enhancedEfficiencyBasisPoints = factors.ordinaryEfficiencyPercent * (100 + bonus);
	factors.specialtyBonusBasisPoints = 100 * bonus;
	factors.scope = damageOnly ? SpellcraftSpecialtyScope::DAMAGE : SpellcraftSpecialtyScope::NUMERICAL;
	result.factors = factors;
	return result;
}

std::optional<size_t> identityIndex(std::string_view identity)
{
	const auto found = std::ranges::find(identities, identity);
	return found == identities.end() ? std::nullopt : std::optional<size_t>(found - identities.begin());
}
}

void validateSchoolSpellcraftSerialization(const JsonNode & development, bool supported)
{
	if(!development.isStruct() || !development.Struct().contains("schoolSpellcraftSpecialties"))
		return;
	if(!supported)
		throw std::runtime_error("School Spellcraft specialties require the new save format");
	const auto & block = development["schoolSpellcraftSpecialties"];
	detail::fields(block, {"version", "overcaster", "darkSavant", "primalFormula", "mireHexer"});
	detail::require(detail::integer(block["version"], 1, 1), "school Spellcraft specialty version");
	for(const auto key : keys)
	{
		const auto & rule = block[std::string(key)];
		detail::fields(rule, {"percentPerLevel", "maximumPercent"});
		detail::require(detail::integer(rule["percentPerLevel"], 0, 1000), "school specialty percentage per level");
		detail::require(detail::integer(rule["maximumPercent"], 0, 200), "school specialty maximum percentage");
	}
}

std::optional<WarlocksFormulaRules> schoolSpellcraftRules(const JsonNode & development, SchoolSpellcraftKind kind)
{
	if(!usesRules(development) || !development.isStruct()
		|| !development.Struct().contains("schoolSpellcraftSpecialties"))
		return std::nullopt;
	validateSchoolSpellcraftSerialization(development, true);
	const auto & rule = development["schoolSpellcraftSpecialties"][std::string(keys.at(static_cast<size_t>(kind)))];
	return WarlocksFormulaRules{static_cast<int>(rule["percentPerLevel"].Integer()),
		static_cast<int>(rule["maximumPercent"].Integer())};
}

SpellcraftCastContext captureSpellcraftContext(const JsonNode & magic, const CGHeroInstance * hero,
	SpellID spell, bool originalHero)
{
	SpellcraftCastContext result{originalHero, std::nullopt};
	if(!originalHero || !hero)
		return result;
	const auto heroType = hero->getHeroTypeID().getNum();
	if(heroType < 0 || !LIBRARY || !LIBRARY->heroh
		|| static_cast<size_t>(heroType) >= LIBRARY->heroh->objects.size()
		|| !LIBRARY->heroh->objects[heroType])
		return result; // Generic hero descriptors retain ordinary coefficient calculation.
	const auto & identity = LIBRARY->heroh->objects[heroType]->getJsonKey();
	const auto index = identityIndex(identity);
	const bool malekith = identity == "core:malekith";
	if(identity == "core:zubin")
		return captureZubinSpellcraftContext(magic, hero, spell, result);
	if(identity == "core:cuthbert")
		return capturePariahContext(magic, hero, spell, result);
	if(identity == "core:solmyr" || identity == "core:astral")
		return captureScaledSpellcraftContext(magic, hero, spell,
			identity == "core:solmyr" ? (isStormLordSpell(spell) ? stormLordDamagePercent(hero) : 0) : practicePercent(hero, spell),
			identity == "core:solmyr", result);
	if(identity == "core:deemer" && isStonefallSpell(spell))
		return captureScaledSpellcraftContext(magic, hero, spell, stonefallDamagePercent(hero), true, result);
	if(identity == "core:alamar" && spell.hasValue() && spell.toSpell()->getJsonKey() == "new-horizons:plague")
		return captureScaledSpellcraftContext(magic, hero, spell, plaguebearerDamagePercent(hero), true, result);
	if(identity == "core:luna" || identity == "core:labetha")
		return captureScaledSpellcraftContext(magic, hero, spell, confluxSpellPotencyPercent(hero, spell),
			identity == "core:luna", result);
	if(!index && !malekith)
		return result;
	std::optional<WarlocksFormulaRules> rule;
	if(index)
		rule = hero->compiledDevelopment()->schoolSpellcraft.at(*index);
	else if(const auto policy = hero->compiledDevelopment()->individual)
		rule = policy->warlocksFormula;
	if(!rule || !newHorizonsMagic::rulesActive(magic)
		|| magic["rulesetVersion"].Integer() != newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		|| !spell.hasValue() || !spell.toSpell() || !spell.toSpell()->isCommonHeroSpell()
		|| !newHorizonsMagic::spellAllowedBySavedRoster(magic, spell)
		|| newHorizonsMagic::isAdventureSpell(magic, spell))
		return result;
	SpellcraftSpecialtyFactors factors;
	factors.schoolPercent = newHorizonsMagic::spellPowerCoefficientPercent(magic, hero, spell);
	factors.ordinaryEfficiencyPercent = newHorizonsMagic::spellcraftEfficiencyPercent(
		magic, newHorizonsMagic::detail::registeredSpellcraftRank(hero));
	const auto increase = cappedSpecialtyContribution(hero->level, rule->percentPerLevel, rule->maximumPercent);
	factors.enhancedEfficiencyBasisPoints = strengthenedSpellcraftBasisPoints(factors.ordinaryEfficiencyPercent, increase);
	if(malekith)
	{
		if(newHorizonsMagic::isImmediateSpecialtyDamageSpell(spell))
			factors.scope = SpellcraftSpecialtyScope::DIRECT_DAMAGE;
	}
	else
	{
		const auto & schools = magic["spells"][spell.toSpell()->getJsonKey()]["schools"].Vector();
		const bool matches = std::ranges::any_of(schools, [&index](const JsonNode & school)
		{
			return std::ranges::find(pairs[*index], school.String()) != pairs[*index].end();
		});
		if(matches)
			factors.scope = *index == 0 ? SpellcraftSpecialtyScope::DAMAGE : SpellcraftSpecialtyScope::NUMERICAL;
	}
	result.factors = factors;
	return result;
}

namespace
{
bool specialtyCounts(const SpellcraftSpecialtyFactors & captured, SpellcraftComponent component)
{
	return captured.scope == SpellcraftSpecialtyScope::NUMERICAL
		|| (captured.scope == SpellcraftSpecialtyScope::DAMAGE && component != SpellcraftComponent::NUMERICAL)
		|| (captured.scope == SpellcraftSpecialtyScope::DIRECT_DAMAGE && component == SpellcraftComponent::DIRECT_DAMAGE);
}
}

int composeSpellcraftCoefficient(const SpellcraftSpecialtyFactors & captured, SpellcraftComponent component,
	int additionalSpellPowerComponentPercent)
{
	if(additionalSpellPowerComponentPercent < 0 || additionalSpellPowerComponentPercent > 200)
		throw std::invalid_argument("Invalid additional Spell Power component percentage");
	const int64_t efficiency = specialtyCounts(captured, component) ? captured.enhancedEfficiencyBasisPoints : captured.ordinaryEfficiencyPercent * 100;
	return static_cast<int>(captured.schoolPercent * efficiency * (100 + additionalSpellPowerComponentPercent) / 10000);
}

int addedSpellcraftBasisPoints(const SpellcraftSpecialtyFactors & captured, SpellcraftComponent component)
{
	const int ordinary = 100 * captured.ordinaryEfficiencyPercent;
	int spellcraft = ordinary;
	if(specialtyCounts(captured, component))
		spellcraft = captured.specialtyBonusBasisPoints != 0 ? ordinary + captured.specialtyBonusBasisPoints
			: captured.enhancedEfficiencyBasisPoints;
	return 100 * (captured.schoolPercent - 100) + spellcraft - 10000;
}


}
