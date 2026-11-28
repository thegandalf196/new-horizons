/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsStrongholdSpecialties.h"
#include <algorithm>
#include <array>
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsRuleValidation.h"
#include "OrdinaryCreatureSpecialtyRegistry.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../nativeRules/CompiledDevelopmentRules.h"
#include "../../nativeRules/PreparedPilotRules.h"

namespace newHorizonsHeroes
{
namespace
{
struct RetainedGrowth
{
	std::string_view hero;
	std::array<std::string_view, 4> fields;
};

constexpr std::array<RetainedGrowth, 7> retainedGrowth{{
	{"core:gurnisson", {"heavyBatterySiegeTermBonusPercent"}},
	{"core:jabarkas", {"furyOfTheHordeAttack", "furyOfTheHordeDefense", "furyOfTheHordeDamage", "orcRageMaximumDamagePercent"}},
	{"core:shiva", {"stormWingsDefenseIgnorePercent", "stormWingsMinimumFlightDistance"}},
	{"core:gretchin", {"goblinFrenzyDamagePercent"}},
	{"core:krellion", {"ogreBloodlustPolicyVersion"}},
	{"core:tyraxor", {"ridersExploitDamagePercent"}},
	{"core:vey", {"archshamanSpellMastery"}}
}};

const RetainedGrowth * growthForHero(std::string_view hero)
{
	const auto found = std::find_if(retainedGrowth.begin(), retainedGrowth.end(),
		[hero](const RetainedGrowth & row) { return row.hero == hero; });
	return found == retainedGrowth.end() ? nullptr : &*found;
}

const RetainedGrowth * growthForCoefficient(std::string_view coefficient)
{
	for(const auto & row : retainedGrowth)
		if(std::any_of(row.fields.begin(), row.fields.end(), [coefficient](std::string_view field)
		{
			return !field.empty() && field == coefficient;
		}))
			return &row;
	return nullptr;
}

bool genericScalingEnabled(const JsonNode & development)
{
	const auto & revised = development["revisedSpecialties"];
	return usesRules(development) && revised.isStruct() && revised["levelScaling"].isStruct();
}

bool ownsRawRecipe(const JsonNode & development, const RetainedGrowth & row)
{
	const auto & ordinary = development["additionalSpecialties"]["ordinaryCreatureSpecialties"];
	if(!ordinary.isStruct())
		return false;
	if(nativeRules::hasPreparedCreatureRow(development, row.hero))
		return true;
	return std::all_of(row.fields.begin(), row.fields.end(), [&](std::string_view field)
	{
		return field.empty() || ordinary.Struct().contains(std::string(field));
	});
}
}

void validateStrongholdLevelScalingRow(const JsonNode & row)
{
	detail::require(row.isStruct(), "Stronghold level scaling map");
	for(const auto & [hero, enabled] : row.Struct())
		detail::require(growthForHero(hero) && enabled.isBool() && enabled.Bool(),
			"Stronghold level scaling hero opt-in");
}

bool strongholdLevelScalingEnabled(const JsonNode & development, std::string_view heroKey)
{
	const auto * row = growthForHero(heroKey);
	if(!row || !genericScalingEnabled(development))
		return false;
	const auto & enabled = development["revisedSpecialties"]["strongholdLevelScaling"][std::string(heroKey)];
	return enabled.isBool() && enabled.Bool() && ownsRawRecipe(development, *row);
}

bool strongholdLevelScalingEnabled(const CGHeroInstance & hero, std::string_view heroKey)
{
	const auto * row = growthForHero(heroKey);
	const auto * compiled = hero.compiledDevelopment();
	if(!row || !hero.getHeroType() || hero.getHeroType()->getJsonKey() != heroKey
		|| !compiled || !compiled->levelScaling || !compiled->strongholdSpecialties.levelScalingHeroes.contains(heroKey))
		return false;
	const bool prepared = hero.getPreparedCreatureMechanics() != nullptr;
	const auto * identity = compiled->ordinary(hero.getHeroTypeID(), prepared);
	if(!identity || row->hero != identity->hero)
		return false;
	return prepared || std::all_of(row->fields.begin(), row->fields.end(), [compiled](std::string_view field)
	{
		return field.empty() || compiled->hasOrdinaryField(field);
	});
}

bool ordinaryLevelScalingEnabled(const JsonNode & development, std::string_view heroKey, std::string_view coefficient)
{
	if(coefficient == "cyclopeanStunChancePercent" || !genericScalingEnabled(development))
		return false;
	const auto * row = growthForCoefficient(coefficient);
	return !row || (row->hero == heroKey && strongholdLevelScalingEnabled(development, heroKey));
}

bool ordinaryLevelScalingEnabled(const CGHeroInstance & hero, std::string_view heroKey, std::string_view coefficient)
{
	const auto * compiled = hero.compiledDevelopment();
	if(coefficient == "cyclopeanStunChancePercent" || !compiled || !compiled->levelScaling)
		return false;
	const auto * row = growthForCoefficient(coefficient);
	return !row || (row->hero == heroKey && strongholdLevelScalingEnabled(hero, heroKey));
}
}
