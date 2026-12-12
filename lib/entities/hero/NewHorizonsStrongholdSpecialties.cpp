/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "NewHorizonsStrongholdSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsLevelScaledRows.h"
#include "NewHorizonsRuleValidation.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../nativeRules/CompiledDevelopmentRules.h"
#include "../../texts/CGeneralTextHandler.h"
#include "../../texts/MetaString.h"

namespace newHorizonsHeroes
{
namespace
{
constexpr auto STRONGHOLD_REVISED_ROW = "revisedSpecialties";
constexpr auto STRONGHOLD_YOG = "core:yog";
constexpr auto STRONGHOLD_STAFFBREAKER_ARTWORK = "newHorizons/heroSpecialties/YogStaffbreaker";

/// getJsonKey returns by value; compare the held string, never a view of it.
bool strongholdIsHero(const CGHeroInstance * hero, const char * key)
{
	return hero && hero->getHeroType() && hero->getHeroType()->getJsonKey() == key;
}

int strongholdInteger(const JsonNode & row, const char * key)
{
	return static_cast<int>(row[key].Integer());
}

const JsonNode * strongholdChild(const JsonNode & row, const char * key)
{
	return row.Struct().contains(key) ? &row[key] : nullptr;
}

std::string strongholdText(const char * id)
{
	return LIBRARY->generaltexth->translate(id);
}
}

int StaffbreakerRules::percentPerStack(int level) const
{
	return efficiencyPercent + efficiencyPercentPerLevel * std::max(1, level);
}

bool requiresStrongholdSpecialtyFormat(const JsonNode & document)
{
	const auto claims = [](const JsonNode & rules)
	{
		if(!rules.isStruct())
			return false;
		const auto & starts = rules["startingSkills"];
		if(starts.isStruct())
		{
			const auto & books = starts["startingBookReplacements"];
			if(books.isStruct() && books.Struct().contains("core:terek"))
				return true;
		}
		const auto & rows = rules["revisedSpecialties"];
		if(!rows.isStruct())
			return false;
		for(const auto * key : {"strongholdLevelScaling", "staffbreaker", "battleHungry", "vendetta", "strongman",
			"spiritTeacher", "victorsMomentum", "spoilsOfRage", "fireballPower"})
			if(rows.Struct().contains(key))
				return true;
		return false;
	};
	if(claims(document))
		return true;
	if(!document.isStruct() || !document["heroes"].isStruct())
		return false;
	const auto & heroes = document["heroes"];
	return claims(heroes["newHorizons"]) || claims(heroes["newHorizonsPerks"]);
}

void validateStrongholdSpecialtyRows(const JsonNode & row)
{
	if(const auto * scaling = strongholdChild(row, "strongholdLevelScaling"))
		validateStrongholdLevelScalingRow(*scaling);
	if(const auto * staffbreaker = strongholdChild(row, "staffbreaker"))
	{
		detail::fields(*staffbreaker, {"efficiencyPercent", "efficiencyPercentPerLevel", "maximumStacks"});
		detail::require(detail::integer((*staffbreaker)["efficiencyPercent"], 1, 100)
			&& detail::integer((*staffbreaker)["efficiencyPercentPerLevel"], 0, 10)
			&& detail::integer((*staffbreaker)["maximumStacks"], 1, 10), "Staffbreaker efficiency and stacks");
	}
	if(const auto * battleHungry = strongholdChild(row, "battleHungry"))
	{
		detail::fields(*battleHungry, {"charges", "levelsPerAdditionalCharge", "maximumCharges"});
		detail::require(detail::integer((*battleHungry)["charges"], 0, 100)
			&& detail::integer((*battleHungry)["levelsPerAdditionalCharge"], 1, 100)
			&& detail::integer((*battleHungry)["maximumCharges"], (*battleHungry)["charges"].Integer(), 100), "Battle Hungry charges");
	}
	if(const auto * vendetta = strongholdChild(row, "vendetta"))
	{
		detail::fields(*vendetta, {"basePercent", "percentPerLevel", "maximumPercent"});
		detail::requireScaledRow(*vendetta, "basePercent", "percentPerLevel", "maximumPercent", 100, "Vendetta");
	}
	if(const auto * strongman = strongholdChild(row, "strongman"))
	{
		if(strongman->Struct().contains("primaryPointsPerBonus"))
		{
			detail::fields(*strongman, {"primaryPointsPerBonus"});
			detail::require(detail::integer((*strongman)["primaryPointsPerBonus"], 1, 100), "Terek primary skill divisor");
		}
		else
		{
			detail::fields(*strongman, {"basePercent", "percentOfBasePerLevel"});
			detail::require(detail::integer((*strongman)["basePercent"], 0, 100)
				&& detail::integer((*strongman)["percentOfBasePerLevel"], 0, 100), "Strongman damage");
		}
	}
	if(const auto * teacher = strongholdChild(row, "spiritTeacher"))
	{
		detail::fields(*teacher, {"baseMentorPermille", "mentorPermillePerLevel", "maximumMentorPermille"});
		detail::requireScaledRow(*teacher, "baseMentorPermille", "mentorPermillePerLevel", "maximumMentorPermille", 1000, "Spirit Teacher");
	}
	if(const auto * momentum = strongholdChild(row, "victorsMomentum"))
	{
		detail::fields(*momentum, {"damagePercent", "damagePermillePerLevel", "maximumDamagePercent"});
		detail::require(detail::integer((*momentum)["damagePercent"], 0, 100)
			&& detail::integer((*momentum)["damagePermillePerLevel"], 0, 100)
			&& detail::integer((*momentum)["maximumDamagePercent"], (*momentum)["damagePercent"].Integer(), 100), "Victor's Momentum damage");
	}
	if(const auto * fireball = strongholdChild(row, "fireballPower"))
	{
		detail::fields(*fireball, {"powerPermille", "powerPermillePerLevel", "maximumPowerPermille"});
		detail::requireScaledRow(*fireball, "powerPermille", "powerPermillePerLevel", "maximumPowerPermille", 1000, "Fireball specialty");
	}
	if(const auto * spoils = strongholdChild(row, "spoilsOfRage"))
	{
		detail::fields(*spoils, {"maximumGems", "levelsPerAdditionalGem"});
		detail::require(detail::integer((*spoils)["maximumGems"], 0, 100)
			&& detail::integer((*spoils)["levelsPerAdditionalGem"], 1, 100), "Spoils of Rage limit");
	}
}

StrongholdSpecialtyRules strongholdSpecialtyRules(const JsonNode & development)
{
	StrongholdSpecialtyRules result;
	if(!development.isStruct() || !development.Struct().contains(STRONGHOLD_REVISED_ROW) || !usesRules(development)
		|| !development[STRONGHOLD_REVISED_ROW].isStruct())
		return result;
	const auto & row = development[STRONGHOLD_REVISED_ROW];
	validateStrongholdSpecialtyRows(row);
	if(const auto * scaling = strongholdChild(row, "strongholdLevelScaling"))
		for(const auto & [heroKey, enabled] : scaling->Struct())
			result.levelScalingHeroes.insert(heroKey);
	if(const auto * staffbreaker = strongholdChild(row, "staffbreaker"))
		result.staffbreaker = StaffbreakerRules{strongholdInteger(*staffbreaker, "efficiencyPercent"),
			strongholdInteger(*staffbreaker, "efficiencyPercentPerLevel"), strongholdInteger(*staffbreaker, "maximumStacks")};
	if(const auto * r = strongholdChild(row, "battleHungry"))
		result.battleHungry = BattleHungryRules{strongholdInteger(*r, "charges"), strongholdInteger(*r, "levelsPerAdditionalCharge"), strongholdInteger(*r, "maximumCharges")};
	if(const auto * r = strongholdChild(row, "vendetta"))
		result.vendetta = detail::scaledRow(*r, "basePercent", "percentPerLevel", "maximumPercent");
	if(const auto * r = strongholdChild(row, "strongman"))
	{
		if(r->Struct().contains("primaryPointsPerBonus"))
			result.strongman = StrongmanRules{0, 0, strongholdInteger(*r, "primaryPointsPerBonus")};
		else
			result.strongman = StrongmanRules{strongholdInteger(*r, "basePercent"), strongholdInteger(*r, "percentOfBasePerLevel")};
	}
	if(const auto * r = strongholdChild(row, "spiritTeacher"))
		result.spiritTeacher = detail::scaledRow(*r, "baseMentorPermille", "mentorPermillePerLevel", "maximumMentorPermille");
	if(const auto * r = strongholdChild(row, "victorsMomentum"))
		result.victorsMomentum = LevelScaledValue{strongholdInteger(*r, "damagePercent") * 10, strongholdInteger(*r, "damagePermillePerLevel"), strongholdInteger(*r, "maximumDamagePercent") * 10};
	if(const auto * r = strongholdChild(row, "fireballPower"))
		result.fireballPower = detail::scaledRow(*r, "powerPermille", "powerPermillePerLevel", "maximumPowerPermille");
	if(const auto * r = strongholdChild(row, "spoilsOfRage"))
		result.spoilsOfRage = SpoilsOfRageRules{strongholdInteger(*r, "maximumGems"), strongholdInteger(*r, "levelsPerAdditionalGem")};
	return result;
}

std::optional<StaffbreakerRules> staffbreakerRules(const CGHeroInstance * hero)
{
	if(!strongholdIsHero(hero, STRONGHOLD_YOG) || !hero->compiledDevelopment())
		return std::nullopt;
	return hero->compiledDevelopment()->strongholdSpecialties.staffbreaker;
}

int staffbreakerPercentPerStack(const CGHeroInstance * hero)
{
	const auto rules = staffbreakerRules(hero);
	return rules ? rules->percentPerStack(static_cast<int>(hero->level)) : 0;
}

const StrongholdSpecialtyRules * strongholdRules(const CGHeroInstance * hero, const char * key)
{
	return strongholdIsHero(hero, key) && hero->compiledDevelopment() ? &hero->compiledDevelopment()->strongholdSpecialties : nullptr;
}

int victorsMomentumDamagePermille(const CGHeroInstance * hero)
{
	const auto * rules = strongholdRules(hero, "core:gundula");
	return rules && rules->victorsMomentum ? rules->victorsMomentum->at(hero->level) : 0;
}

int spoilsOfRageGemLimit(const CGHeroInstance * hero)
{
	const auto * rules = strongholdRules(hero, "core:saurug");
	return rules && rules->spoilsOfRage ? rules->spoilsOfRage->maximumGems
		+ static_cast<int>(hero->level) / rules->spoilsOfRage->levelsPerAdditionalGem : 0;
}

bool strongholdSpecialtyRetiresHistorical(const CGHeroInstance & hero)
{
	if(!hero.getHeroType() || !hero.compiledDevelopment())
		return false;
	const auto key = hero.getHeroType()->getJsonKey();
	const auto & rules = hero.compiledDevelopment()->strongholdSpecialties;
	return (key == "core:yog" && rules.staffbreaker) || (key == "core:cragHack" && rules.battleHungry)
		|| (key == "core:dessa" && rules.vendetta) || (key == "core:terek" && rules.strongman)
		|| (key == "core:oris" && rules.spiritTeacher) || (key == "core:gundula" && rules.victorsMomentum)
		|| (key == "core:saurug" && rules.spoilsOfRage) || (key == "core:zubin" && rules.fireballPower);
}

bool resolveStrongholdSpecialtyPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * capturedHero, SpecialtyPresentation & result)
{
	if(hero.getJsonKey() != STRONGHOLD_YOG)
		return false;
	const auto rules = strongholdSpecialtyRules(development).staffbreaker;
	if(!rules)
		return false;
	const int level = capturedHero ? std::max(1, static_cast<int>(capturedHero->level)) : 1;
	const int perStack = rules->percentPerStack(level);
	result.name = strongholdText("new-horizons.heroSpecialty.staffbreaker.name");
	result.artwork = STRONGHOLD_STAFFBREAKER_ARTWORK;
	MetaString summary = MetaString::createFromTextID("new-horizons.heroSpecialty.staffbreaker.summary");
	summary.replaceNumber(perStack);
	summary.replaceNumber(rules->maximumStacks);
	result.summary = summary.toString(LIBRARY->generaltexth.get());
	MetaString description = MetaString::createFromTextID("new-horizons.heroSpecialty.staffbreaker.description");
	description.replaceNumber(rules->maximumStacks);
	description.replaceNumber(rules->efficiencyPercent);
	description.replaceNumber(rules->efficiencyPercentPerLevel);
	description.replaceNumber(perStack);
	description.replaceNumber(static_cast<int64_t>(perStack) * rules->maximumStacks);
	result.description = description.toString(LIBRARY->generaltexth.get());
	return true;
}
}
