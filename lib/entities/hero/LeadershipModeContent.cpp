/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "LeadershipModeContent.h"
#include "../../callback/IGameInfoCallback.h"
#include "../../json/JsonNode.h"
#include "../../CSkillHandler.h"

#include <regex>

namespace leadershipModeContent
{
namespace
{
SecondarySkill decodedSkill(const char * id)
{
	const auto value = SecondarySkill::decode(id);
	return value < 0 ? SecondarySkill(SecondarySkill::NONE) : SecondarySkill(value);
}

void replaceText(JsonNode & node, const std::regex & pattern, const char * replacement)
{
	if(node.isString())
		node.String() = std::regex_replace(node.String(), pattern, replacement);
}
}

bool hidesSkill(LeadershipMode mode, SecondarySkill skill)
{
	if(leadershipModes::offersAuthority(mode) || skill == SecondarySkill::NONE)
		return false;
	// Hot in offer and reward eligibility loops: compare the registered key, no lookup.
	const auto * definition = skill.toSkill();
	return definition && definition->getJsonKey() == AUTHORITY_ID;
}

SecondarySkill grantedSkill(LeadershipMode mode, SecondarySkill skill)
{
	if(!hidesSkill(mode, skill))
		return skill;
	const auto replacement = decodedSkill(NO_MODE_AUTHORITY_REPLACEMENT_ID);
	return replacement == SecondarySkill::NONE ? skill : replacement;
}

SecondarySkill grantedSkill(const IGameInfoCallback * world, SecondarySkill skill)
{
	return grantedSkill(world ? world->getLeadershipMode() : leadershipModes::DEFAULT, skill);
}

void resolveStartingSkills(LeadershipMode mode, std::vector<std::pair<SecondarySkill, ui8>> & skills)
{
	if(leadershipModes::offersAuthority(mode))
		return;
	std::vector<std::pair<SecondarySkill, ui8>> resolved;
	for(const auto & [skill, rank] : skills)
	{
		const auto granted = grantedSkill(mode, skill);
		const auto existing = std::find_if(resolved.begin(), resolved.end(),
			[granted](const auto & value) { return value.first == granted; });
		if(existing == resolved.end())
			resolved.emplace_back(granted, rank);
		else
			existing->second = std::max(existing->second, rank);
	}
	skills = std::move(resolved);
}

void adaptPerkCatalogue(LeadershipMode mode, JsonNode & perkRules)
{
	if(leadershipModes::discountsSkeletonRequirement(mode) || !perkRules.isStruct())
		return;
	auto & necromancy = perkRules["skills"]["new-horizons:necromancy"];
	if(!necromancy.isStruct())
		return;
	const std::regex summaryDiscount("; Skeletons and Skeleton Warriors require [0-9]+% less Leadership");
	const std::regex detailDiscount(" All commanded Skeletons and Skeleton Warriors receive a [0-9]+% total Leadership "
		"Requirement reduction, rounded upward with a minimum of one; Lord of the Dead replaces this with [0-9]+%\\.");
	for(const auto * rank : {"basic", "advanced", "expert"})
	{
		auto & row = necromancy["ranks"][rank];
		if(!row.isStruct())
			continue;
		replaceText(row["description"], summaryDiscount, "");
		replaceText(row["effect"]["description"], summaryDiscount, "");
		replaceText(row["details"], detailDiscount, "");
	}
	if(!necromancy["perks"].isVector())
		return;
	const auto health = std::to_string(NO_MODE_LORD_OF_THE_DEAD_HEALTH_PERCENT);
	const auto summary = "Skeletons and Skeleton Warriors gain +" + health + "% maximum Health in combat.";
	for(auto & perk : necromancy["perks"].Vector())
	{
		if(perk["id"].String() != "new-horizons:necromancy.lordOfTheDead")
			continue;
		perk["description"].String() = summary;
		perk["effect"]["description"].String() = summary;
		perk["details"].String() = "Skeletons and Skeleton Warriors commanded by this hero have +" + health
			+ "% maximum Health in combat. This match uses Unlimited Leadership, so Lord of the Dead grants Health "
			"instead of a Leadership Requirement reduction.";
	}
}
}
