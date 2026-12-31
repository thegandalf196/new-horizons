/*
 * NecromancyItems.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "NecromancyItems.h"
#include "HomelandRegalia.h"
#include "NewHorizonsNecromancy.h"
#include "NewHorizonsReclaimer.h"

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

bool strengthensNecromancy(const CGHeroInstance & hero)
{
	return hero.getNewHorizonsNecromancyRank() > 0 && homelandRegalia::worn(&hero);
}

NecromancyResult withWights(const NecromancyResult & raised)
{
	auto result = raised;
	const int32_t wights = raised.skeletonsRaised / homelandRegalia::RAISED_FOR_ONE_WIGHT;
	if(!raised.applied || wights <= 0)
		return result;
	// A Wight counts for six Skeletons in the summary. The hero pays nothing for the better body.
	const auto mana = raised.manaRecovered;
	result.skeletonsRaised -= wights;
	result.wightsRaised += wights;
	result.skeletonsOffered += 5 * wights;
	finalizeRaisedResult(result, 0, 0, nullptr);
	result.manaRecovered = mana;
	return result;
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
		+ std::clamp<int64_t>(combined, 0, 100)
		+ (strengthensNecromancy(hero) ? homelandRegalia::RAISING_POINTS : 0));
}
}
