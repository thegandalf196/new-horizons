/*
* BuyArmyBehavior.cpp, part of VCMI engine
*
* Authors: listed in file AUTHORS in main folder
*
* License: GNU General Public License v2.0 or later
* Full text of license available in license.txt file, in main folder
*
*/
#include "StdInc.h"
#include "BuyArmyBehavior.h"
#include "CaravanReinforcement.h"
#include "../AIGateway.h"
#include "../AIUtility.h"
#include "../GovernorRecruitmentAI.h"
#include "../Goals/BuyArmy.h"
#include "../Engine/Nullkiller.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapObjects/NewHorizonsEstates.h"

namespace NK2AI
{

using namespace Goals;

std::string BuyArmyBehavior::toString() const
{
	return "Buy army";
}

Goals::TGoalVec BuyArmyBehavior::decompose(const Nullkiller * aiNk) const
{
	Goals::TGoalVec tasks;
	if(aiNk->cc->caravansEnabled())
		for(const auto * caravan : aiNk->cc->getActiveCaravans())
			if(const auto redirection = planCaravanRedirection(*aiNk, *caravan))
				tasks.push_back(Goals::sptr(*redirection));

	const auto heroes = aiNk->cc->getHeroesInfo();
	if(heroes.empty())
		return tasks;

	// Simplification: Moved this call before getting into the decomposer
	// aiNk->dangerHitMap->updateHitMap();

	for(const auto town : aiNk->cc->getTownsInfo())
	{
		uint8_t closestThreat = aiNk->dangerHitMap->getTileThreat(town->visitablePos()).fastestDanger.turn;
		if(closestThreat >= 2 && aiNk->buildAnalyzer->isGoldPressureOverMax() && !town->hasBuilt(BuildingID::CITY_HALL) &&
		   aiNk->cc->canBuildStructure(town, BuildingID::CITY_HALL) != EBuildingState::FORBIDDEN)
		{
			return tasks;
		}

		if(const auto caravan = planCaravanReinforcement(*aiNk, *town))
			tasks.push_back(Goals::sptr(*caravan));

		const auto * buyer = newHorizonsEstates::recruitmentBuyer(town->getUpperArmy());
		auto sources = governedRecruitmentDwellings(*aiNk->aiGw, *town);
		if(const auto * portal = aiNk->aiGw->getBestPortalRecruitmentDwelling(town, town->getUpperArmy()))
			if(!vstd::contains(sources, portal))
				sources.push_back(portal);
		sources.insert(sources.begin(), town);
		std::vector<std::shared_ptr<CCreatureSet>> supply;
		for(const auto * source : sources)
			supply.push_back(aiNk->armyManager->getArmyAvailableToBuyAsCCreatureSet(source, aiNk->getFreeResources(), buyer));

		for(const CGHeroInstance * targetHero : heroes)
		{
			if(aiNk->heroManager->getHeroRoleOrDefaultInefficient(targetHero) == HeroRole::MAIN)
			{
				uint64_t reinforcement = 0;
				for(size_t index = 0; index < sources.size(); ++index)
				{
					if(!supply[index])
						continue;
					auto available = aiNk->armyManager->howManyReinforcementsCanGet(
						targetHero, targetHero, supply[index].get(), TerrainId::NONE);
					if(available)
						vstd::amin(available, aiNk->armyManager->howManyReinforcementsCanBuy(town->getUpperArmy(), sources[index]));
					reinforcement = std::max(reinforcement, available);
				}

				if(reinforcement)
				{
					tasks.push_back(Goals::sptr(Goals::BuyArmy(town, reinforcement).setpriority(reinforcement)));
				}
			}
		}
	}

	return tasks;
}

}
