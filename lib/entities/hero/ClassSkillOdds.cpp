/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ClassSkillOdds.h"
#include "CHeroClass.h"
#include "LeadershipModeContent.h"
#include "NewHorizonsHeroRules.h"
#include "../../callback/IGameInfoCallback.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace newHorizonsHeroes
{
std::vector<ClassSkillOdd> classSkillOdds(const CGHeroInstance & hero)
{
	const auto & rules = hero.getPrimaryGrowthRules();
	const bool canonical = usesSkillOfferWeights(rules);
	const auto mode = hero.cb ? hero.cb->getLeadershipMode() : leadershipModes::DEFAULT;
	const auto ownFactionSkill = canonical ? factionSkill(rules, hero.getFactionID()) : std::optional<SecondarySkill>();
	const auto hidden = [&](SecondarySkill skill)
	{
		if(leadershipModeContent::hidesSkill(mode, skill))
			return true;
		// Legacy classes have no faction-skill registry and keep their exact roster.
		return canonical && isFactionSkill(rules, skill)
			&& (!ownFactionSkill || !isFactionSkillForFaction(rules, hero.getFactionID(), skill));
	};

	std::vector<ClassSkillOdd> odds;
	if(canonical)
	{
		// This hero's saved class row, not the current module's defaults.
		for(const auto & [id, weight] : rules["skillOfferWeights"].Struct())
		{
			const int decoded = SecondarySkill::decode(id);
			if(decoded >= 0 && !hidden(SecondarySkill(decoded)))
				odds.push_back({SecondarySkill(decoded), id, std::max<int>(0, weight.Integer())});
		}
	}
	else
	{
		for(const auto & [skill, weight] : hero.getHeroClass()->secSkillProbability)
			if(!hidden(skill))
				odds.push_back({skill, SecondarySkill::encode(skill.getNum()), std::max(1, weight)});
	}
	return odds;
}

int totalWeight(const std::vector<ClassSkillOdd> & odds)
{
	int total = 0;
	for(const auto & entry : odds)
		total += entry.weight;
	return total;
}
}

VCMI_LIB_NAMESPACE_END
