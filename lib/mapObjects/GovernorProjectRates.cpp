/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjects.h"
#include "GovernorProjectBalance.h"
#include "GovernorExperience.h"
#include "GovernorResearch.h"
#include "GovernorProjectRanks.h"
#include "GovernorFactionProjects.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "EstatesStewardship.h"
#include "TownDevelopment.h"
#include "TownSpecialization.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../bonuses/PrimarySkillPolicy.h"
#include "../json/JsonNode.h"
#include "../spells/NewHorizonsMagic.h"
#include "../entities/hero/LeadershipModeContent.h"

#include <limits>

namespace newHorizonsGovernors
{
namespace
{
bool remainsAdministrativeAtDawn(const Bonus * bonus)
{
	return Bonus::Permanent(bonus)
		|| ((Bonus::NDays(bonus) || Bonus::OneWeek(bonus)) && bonus->turnsRemain > 1);
}

int administrativePrimary(const CGHeroInstance & hero, PrimarySkill skill)
{
	const auto selector = Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(skill))
		.And(CSelector(remainsAdministrativeAtDawn));
	const BonusList bonuses(*hero.getAllBonuses(selector));
	const int projected = primarySkillPolicy::projectedValue(skill, bonuses,
		hero.usesPrimaryGrowth() ? &hero.getPrimaryGrowthRules() : nullptr);
	const int sage = skill == PrimarySkill::KNOWLEDGE && hero.hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.sage") ? 50 : 0;
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(), static_cast<int64_t>(projected) + sage));
}

int64_t administrativeRating(const CGHeroInstance & hero, BonusType type, int64_t current)
{
	const BonusList all(*hero.getAllBonuses(Selector::type()(type)));
	const BonusList surviving(*hero.getAllBonuses(Selector::type()(type).And(CSelector(remainsAdministrativeAtDawn))));
	return std::max<int64_t>(0, current - all.totalValue() + surviving.totalValue());
}
}

namespace detail
{
int balance(const IGameInfoCallback & callback, const char * key, int fallback)
{
	const auto & value = callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)[key];
	if(value.isNull())
		return fallback;
	if(value.getType() != JsonNode::JsonType::DATA_INTEGER || value.Integer() < 0 || value.Integer() > 1000000)
		throw std::runtime_error("Invalid Governor project balance value");
	return static_cast<int>(value.Integer());
}

int balanceAt(const IGameInfoCallback & callback, const char * key, size_t index, int fallback)
{
	const auto & values = callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)[key];
	if(values.isNull())
		return fallback;
	if(!values.isVector() || index >= values.Vector().size())
		throw std::runtime_error("Missing Governor project balance row");
	const auto & value = values.Vector().at(index);
	if(value.getType() != JsonNode::JsonType::DATA_INTEGER || value.Integer() < 0 || value.Integer() > 1000000)
		throw std::runtime_error("Invalid Governor project balance row");
	return static_cast<int>(value.Integer());
}
}

bool projectsEnabled(const IGameInfoCallback & callback)
{
	return callback.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS);
}

WorkRate workRate(const CGHeroInstance & hero, ProjectType type, SpellID spell)
{
	const auto & callback = *hero.cb;
	WorkRate rate;
	rate.base = static_cast<int64_t>(detail::balance(callback, "baseWork", 100)) * WORK_SCALE;
	int rank = 0;
	int64_t attributeNumerator = 0;
	int64_t attributeDenominator = 1;
	int perkPercent = 0;
	switch(type)
	{
		case ProjectType::JURISDICTION:
		case ProjectType::MINE:
		case ProjectType::MINE_GUARDS:
			rank = hero.getPerkSkillRank("new-horizons:estates");
			break;
		case ProjectType::DWELLING:
		{
			rank = hero.getPerkSkillRank("new-horizons:recruitment");
			// No Leadership: a fixed rate stands in for the administrator's rating.
			if(!leadershipModes::developsWithAdministrativeLeadership(callback.getLeadershipMode()))
				attributeNumerator = detail::balance(callback, "noLeadershipDwellingRating",
					leadershipModeContent::NO_MODE_DWELLING_ATTRIBUTE_RATING);
			else if(const auto capacity = hero.getLeadershipCapacity())
				attributeNumerator = administrativeRating(hero, BonusType::LEADERSHIP, capacity->capacity);
			attributeDenominator = 10000;
			if(hero.hasActivePerk("new-horizons:recruitment", "new-horizons:recruitment.externalRecruiter"))
				perkPercent = detail::balance(callback, "externalRecruiterBonusPercent", 15);
			break;
		}
		case ProjectType::FORTIFICATIONS:
		{
			rank = hero.getPerkSkillRank("new-horizons:warMachines");
			if(const auto siege = hero.getSiegeCapabilities())
				attributeNumerator = administrativeRating(hero, BonusType::SIEGE_RATING, siege->siegeRating);
			attributeDenominator = 400;
			break;
		}
		case ProjectType::SPELL_RESEARCH:
		case ProjectType::SCRIPTORIUM:
			for(const auto skill : newHorizonsMagic::spellSchoolSkills(callback.getMagicRules(), spell))
				rank = std::max(rank, static_cast<int>(hero.getSecSkillLevel(skill)));
			attributeNumerator = 75LL * std::max(0, administrativePrimary(hero, PrimarySkill::KNOWLEDGE))
				+ 25LL * std::max(0, administrativePrimary(hero, PrimarySkill::SPELL_POWER));
			attributeDenominator = 100000;
			if(hero.hasActivePerk("new-horizons:learning", "new-horizons:learning.scholar"))
				perkPercent = detail::balance(callback, "scholarBonusPercent", 20);
			break;
		case ProjectType::RESEARCH_PROGRAM:
		case ProjectType::CISTERNS:
		case ProjectType::LIBRARY_OBSERVATORY:
		case ProjectType::MYSTIC_POND:
		case ProjectType::DEEP_PORTAL:
		case ProjectType::VISITING_FELLOWS:
		case ProjectType::ARCANE_RESERVOIR:
		case ProjectType::STORMCLOUDS:
		case ProjectType::CHANGE_POND_FOCUS:
		case ProjectType::CHANGE_LIBRARY_FOCUS:
			rank = hero.getPerkSkillRank("new-horizons:learning");
			break;
		case ProjectType::NONE:
			return rate;
		default:
			rank = hero.getPerkSkillRank("new-horizons:estates");
			break;
	}
	rate.skill = rate.base * detail::balance(callback, "rankBonusPercent", 15) * std::clamp(rank, 0, 3) / 100;
	const int attributeCap = detail::balance(callback, "attributeCapPercent", 20);
	attributeNumerator = std::min(attributeNumerator, attributeDenominator * attributeCap / 100);
	rate.attributes = rate.base * attributeNumerator / attributeDenominator;
	rate.perks = rate.base * perkPercent / 100;
	rate.total = std::min(rate.base * detail::balance(callback, "rateCapPercent", 200) / 100,
		rate.base + rate.skill + rate.attributes + rate.perks);
	return rate;
}

int64_t workPerDawn(const CGTownInstance & town, ProjectType type, SpellID spell)
{
	const auto * governor = newHorizonsEstates::townSteward(town);
	if(!governor)
		return 0;
	const auto rate = workRate(*governor, type, spell);
	const int bonus = spellProjectType(type)
		? researchProgramWorkBonusPercent(town) + factionResearchWorkBonusPercent(town, spell) : 0;
	return std::min(rate.base * detail::balance(*town.cb, "rateCapPercent", 200) / 100,
		rate.total + rate.base * bonus / 100);
}

ServiceExperienceBreakdown serviceExperienceBreakdown(const CGTownInstance & town, const CGHeroInstance & hero)
{
	ServiceExperienceBreakdown rate;
	if(!enabled(*town.cb))
		return rate;

	if(!projectsEnabled(*town.cb))
		rate.base = 150;
	else if(!town.cb->getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["townExperienceBase"].isNull())
	{
		rate.usesTownDevelopment = true;
		rate.base = detail::balance(*town.cb, "townExperienceBase", 55);
		rate.development = static_cast<int64_t>(newHorizonsTowns::developmentLevel(town))
			* detail::balance(*town.cb, "townExperiencePerLevel", 7);
	}
	else
	{
		const auto tier = std::clamp(town.hallLevel(), 0, 3);
		rate.base = detail::balanceAt(*town.cb, "hallExperience", tier, 50 + 25 * tier);
	}
	if(const auto specialty = newHorizonsTowns::specialization(town))
		rate.specialization = specialty->governorExperience;

	const auto rawExperience = rate.base + rate.development + rate.specialization;
	rate.total = hero.calculateXp(rawExperience);
	rate.learning = rate.total - rawExperience;
	return rate;
}

int64_t serviceExperience(const CGTownInstance & town, const CGHeroInstance & hero)
{
	return serviceExperienceBreakdown(town, hero).total;
}
}
