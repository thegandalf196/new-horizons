/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "PrimaryByLevel.h"
#include "NewHorizonsRuleValidation.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/Limiters.h"
#include "../../bonuses/Updaters.h"
#include "../../json/JsonNode.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../nativeRules/CompiledDevelopmentRules.h"
#include <algorithm>

namespace newHorizonsHeroes
{
namespace
{
std::string pointsText(const std::array<int, GameConstants::PRIMARY_SKILLS> & points)
{
	static constexpr std::array names = {"Attack", "Defense", "Spell Power", "Knowledge"};
	if(points[0] > 0 && std::ranges::all_of(points, [&points](int value) { return value == points[0]; }))
		return "+" + std::to_string(points[0]) + " to all four Attributes";
	std::string result;
	for(size_t i = 0; i < points.size(); ++i)
		if(points[i] > 0)
			result += (result.empty() ? "+" : " and +") + std::to_string(points[i]) + " " + names[i];
	return result.empty() ? "nothing" : result;
}
}

std::array<int, GameConstants::PRIMARY_SKILLS> PrimaryByLevel::at(int level) const
{
	auto result = perStep;
	for(auto & points : result)
		points *= std::max(0, level) / levelStep;
	return result;
}

std::string PrimaryByLevel::gainText() const
{
	return pointsText(perStep);
}

std::string PrimaryByLevel::description(int level) const
{
	return "Gains " + gainText() + " every " + std::to_string(levelStep) + " levels: at level "
		+ std::to_string(levelStep) + ", " + std::to_string(2 * levelStep) + ", " + std::to_string(3 * levelStep)
		+ " and so on. This comes on top of the Attribute point of each level. So far: " + pointsText(at(level)) + ".";
}

PrimaryByLevel parsePrimaryByLevel(const JsonNode & row)
{
	detail::fields(row, {"levelStep", "primaryPerStep"});
	detail::require(detail::integer(row["levelStep"], 1, 100), "levels between Attribute points of a specialty");
	const auto & points = row["primaryPerStep"];
	PrimaryByLevel result;
	detail::require(points.isVector() && points.Vector().size() == result.perStep.size(), "four Attributes of a specialty");
	result.levelStep = static_cast<int>(row["levelStep"].Integer());
	for(size_t i = 0; i < result.perStep.size(); ++i)
	{
		detail::require(detail::integer(points.Vector()[i], 0, 10), "Attribute points of a specialty");
		result.perStep[i] = static_cast<int>(points.Vector()[i].Integer());
	}
	return result;
}

const PrimaryByLevel * primaryByLevel(const CGHeroInstance & hero)
{
	const auto rules = hero.getHeroTypeID().hasValue() ? hero.compiledDevelopment() : nullptr;
	return rules ? rules->primaryByLevel(hero.getHeroTypeID()) : nullptr;
}

std::vector<std::shared_ptr<Bonus>> primaryByLevelArmyBonuses(const CGHeroInstance & hero)
{
	std::vector<std::shared_ptr<Bonus>> result;
	const auto * rule = primaryByLevel(hero);
	if(!rule)
		return result;
	for(const auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE})
	{
		const int perStep = rule->perStep[skill.getNum()];
		if(perStep <= 0)
			continue;
		auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::HERO_SPECIAL,
			0, BonusSourceID(hero.getHeroTypeID()), BonusSubtypeID(skill));
		bonus->stacking = std::string("new-horizons:primaryByLevel:") + (skill == PrimarySkill::ATTACK ? "attack" : "defense");
		bonus->limiter = std::make_shared<CreatureLevelLimiter>(); // any creature, never the hero
		bonus->updater = std::make_shared<GrowsWithLevelUpdater>(20 * perStep, rule->levelStep);
		result.push_back(std::move(bonus));
	}
	return result;
}
}
