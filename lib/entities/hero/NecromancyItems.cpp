/*
 * NecromancyItems.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "NecromancyItems.h"

#include "../../bonuses/BonusList.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../artifact/CArtifact.h"

namespace newHorizonsNecromancy
{
int raisingRank(const CGHeroInstance & hero)
{
	if(const int rank = hero.getNewHorizonsNecromancyRank(); rank > 0)
		return rank;
	if(!hero.compiledDevelopment()->active())
		return 0;
	int result = 0;
	const TConstBonusListPtr bonuses = hero.getBonusesOfType(BonusType::IMPROVED_NECROMANCY);
	for(const auto & bonus : *bonuses)
		if(bonus->source == BonusSource::ARTIFACT)
			result = std::max(result, bonus->val);
	return std::clamp(result, 0, 3);
}

int32_t itemPercentagePoints(const CGHeroInstance & hero)
{
	int64_t single = 0;
	int64_t combined = 0;
	const TConstBonusListPtr bonuses = hero.getBonusesOfType(BonusType::UNDEAD_RAISE_PERCENTAGE);
	for(const auto & bonus : *bonuses)
		if(bonus->source == BonusSource::ARTIFACT)
			(bonus->sid.as<ArtifactID>().toArtifact()->isCombined() ? combined : single) += bonus->val;
	return static_cast<int32_t>(std::clamp<int64_t>(single, 0, MAX_ITEM_PERCENTAGE_POINTS)
		+ std::clamp<int64_t>(combined, 0, 100));
}
}
