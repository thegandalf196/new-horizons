/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownBuildingPresentation.h"
#include "NewHorizonsBuildingVisitHelp.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorHallEconomy.h"

std::string townBuildingPresentation::description(const CGTownInstance & town, const CBuilding & building)
{
	if(building.bid == BuildingID::VILLAGE_HALL || building.bid == BuildingID::TOWN_HALL
		|| building.bid == BuildingID::CITY_HALL || building.bid == BuildingID::CAPITOL)
	{
		const auto income = newHorizonsGovernors::buildingIncome(town, building.bid);
		return "Provides " + std::to_string(income[EGameResID::GOLD]) + " Gold per day before income handicap.";
	}
	const auto & callback = GAME->interface()->cb;
	const auto description = newHorizonsBuildingVisitHelp::lighthouseDescription(
		building.getUniqueTypeID(), callback->getHeroDevelopmentRules(), callback->getHeroCapabilityRules());
	return description.empty() ? building.getDescriptionTranslated() : description.toString(&GAME->translator());
}

MetaString townBuildingPresentation::visitStatus(const CGTownInstance * town, BuildingID building)
{
	if(!town || !town->getTown() || !town->hasBuilt(building)
		|| !GAME || !GAME->interface() || !GAME->interface()->cb)
		return {};

	const auto & callback = static_cast<const IGameInfoCallback &>(*GAME->interface()->cb);
	if(!newHorizonsMagic::rulesActive(callback.getMagicRules()))
		return {};

	const auto found = town->rewardableBuildings.find(building);
	if(found == town->rewardableBuildings.end() || !found->second)
		return {};

	const CGHeroInstance * hero = town->getVisitingHero();
	if(!hero)
		hero = town->getGarrisonHero();

	return newHorizonsBuildingVisitHelp::heroVisitStatus(*found->second, hero);
}
