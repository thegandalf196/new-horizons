/*
 * HeroCommandCoefficient.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroCommand.h"
#include "HeroCommandCoefficient.h"
#include "NewHorizonsCommandResources.h"
#include "NewHorizonsWarfare.h"
#include "HeroCommandCoefficientMath.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/PrimarySkillPolicy.h"
#include "../mapObjects/CGHeroInstance.h"

namespace heroCommands
{
namespace
{
constexpr char COMMAND_SKILL[] = "new-horizons:command";
constexpr char AGGRESSIVE_COMMANDER_PERK[] = "new-horizons:command.aggressiveCommander";
constexpr char DEFENSIVE_COMMANDER_PERK[] = "new-horizons:command.defensiveCommander";
constexpr int BASIC_COMMANDER_EFFICIENCY_BONUS_PERCENT = 20;
}

CoefficientInputs::CoefficientInputs(const CGHeroInstance & hero, TConstBonusListPtr projectedPrimary)
	: hero(hero), projectedPrimary(std::move(projectedPrimary)) {}

CoefficientInputs CoefficientInputs::native(const CGHeroInstance & hero)
{
	return CoefficientInputs(hero, nullptr);
}

CoefficientInputs CoefficientInputs::projected(const CGHeroInstance & policy, TConstBonusListPtr primaryBonuses)
{
	if(!primaryBonuses || std::ranges::any_of(*primaryBonuses, [](const auto & record)
		{ return !record || record->type != BonusType::PRIMARY_SKILL; }))
		throw std::invalid_argument("Projected coefficient requires its actual primary query result");
	return CoefficientInputs(policy, std::move(primaryBonuses));
}

int CoefficientInputs::primary(PrimarySkill skill) const
{
	if(!projectedPrimary)
		return hero.getPrimSkillLevel(skill); // Native adapter only; no owned error fallback.
	return primarySkillPolicy::projectedValue(skill, *projectedPrimary,
		hero.usesPrimaryGrowth() ? std::optional<int>(hero.compiledDevelopment()->maximumPrimary()) : std::nullopt);
}

int attributeEfficiencyPercent(const CGHeroInstance & hero, PrimarySkill attribute, int divineMandateEfficiencyBonusPercent, bool includeCommanderPerks)
{
	const auto warfare = newHorizonsWarfare::policy(&hero);
	int efficiency = efficiencyPercent(hero) + std::clamp(divineMandateEfficiencyBonusPercent, 0,
		warfare ? 2000 : (newHorizonsCommand::usesPerkRules(&hero) ? 60 : 15));
	efficiency += hero.valOfBonuses(BonusType::ORDER_EFFICIENCY);
	if(includeCommanderPerks && attribute == PrimarySkill::ATTACK
		&& hero.hasActivePerk(COMMAND_SKILL, AGGRESSIVE_COMMANDER_PERK))
		efficiency += warfare ? warfare->aggressiveEfficiencyBonusPercent : BASIC_COMMANDER_EFFICIENCY_BONUS_PERCENT;
	if(includeCommanderPerks && attribute == PrimarySkill::DEFENSE
		&& hero.hasActivePerk(COMMAND_SKILL, DEFENSIVE_COMMANDER_PERK))
		efficiency += warfare ? warfare->defensiveEfficiencyBonusPercent : BASIC_COMMANDER_EFFICIENCY_BONUS_PERCENT;
	return efficiency;
}

int coefficient(const JsonNode & effect, const CoefficientInputs & inputs,
	int divineMandateEfficiencyBonusPercent, bool includeCommanderPerks)
{
	const int attackEfficiency = attributeEfficiencyPercent(inputs.policy(), PrimarySkill::ATTACK, divineMandateEfficiencyBonusPercent, includeCommanderPerks);
	const int defenseEfficiency = attributeEfficiencyPercent(inputs.policy(), PrimarySkill::DEFENSE, divineMandateEfficiencyBonusPercent, includeCommanderPerks);
	if(effect["cap"].isNumber())
		return cappedCoefficient(effect, inputs.primary(PrimarySkill::ATTACK), inputs.primary(PrimarySkill::DEFENSE),
			attackEfficiency, defenseEfficiency);
	return coefficientMath::boundedCoefficient({effect["base"].Float(), effect["attack"].Float() * attackEfficiency / 100.0,
		effect["defense"].Float() * defenseEfficiency / 100.0},
		{1, inputs.primary(PrimarySkill::ATTACK), inputs.primary(PrimarySkill::DEFENSE)});
}

int coefficient(const JsonNode & effect, const CGHeroInstance & hero)
{
	return coefficient(effect, hero, 0);
}

int coefficient(const JsonNode & effect, const CGHeroInstance & hero,
	int divineMandateEfficiencyBonusPercent)
{
	return coefficient(effect, CoefficientInputs::native(hero), divineMandateEfficiencyBonusPercent, true);
}
}
