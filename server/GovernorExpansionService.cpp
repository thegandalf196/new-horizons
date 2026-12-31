/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorExpansionService.h"
#include "ItemVisits.h"
#include "CGameHandler.h"
#include "GovernorFactionService.h"
#include "TownSpecializationVisit.h"
#include "processors/PatronessVisit.h"
#include "../lib/entities/building/CBuilding.h"
#include "../lib/bonuses/Bonus.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/GovernorFoundry.h"
#include "../lib/mapObjects/GovernorProjectExpansion.h"
#include "../lib/mapObjects/IMarket.h"
#include "../lib/networkPacks/GovernorProjectPacks.h"
#include "../lib/networkPacks/PacksForClient.h"

namespace newHorizonsGovernors
{
namespace
{
const CGTownInstance * marketTown(const CGameHandler & handler, const IMarket & market)
{
	return handler.gameState().getTown(market.getObjInstanceID());
}
}

void spendWeeklyAllowance(CGameHandler & handler, const CGTownInstance & town, ProjectType type, int amount)
{
	if(amount <= 0)
		return;
	GovernorAllowanceSpent spent;
	spent.town = town.id;
	spent.type = type;
	spent.week = foundryWeek(handler.gameInfo().getCalendar());
	spent.amount = amount;
	handler.sendAndApply(spent);
}

void serveTownArrival(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero)
{
	newHorizonsPatroness::collectOnArrival(handler, town, hero);
	newHorizonsTowns::applyVeteransHallArrival(handler, town, hero);
	itemVisits::townPays(handler, town, hero);
	drillHero(handler, town, hero);
	holdWarSeminar(handler, town, hero, false);
}

void spendPublicWorksOrder(CGameHandler & handler, const CGTownInstance & town, const CBuilding & building, bool force)
{
	if(!force && building.mode == CBuilding::BUILD_NORMAL && nextBuildingUsesPublicWorks(town))
		spendWeeklyAllowance(handler, town, ProjectType::PUBLIC_WORKS, 1);
}

void drillHero(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero)
{
	if(!canDrillHero(town, hero))
		return;
	const auto bonuses = armoryDrillBonuses(town);
	if(bonuses.empty())
		return;
	// The receipt precedes the bonus, so a reentrant visit cannot drill twice.
	spendWeeklyAllowance(handler, town, ProjectType::ARMORY_DRILLS, 1);
	for(const auto & bonus : bonuses)
	{
		GiveBonus grant(GiveBonus::ETarget::OBJECT, hero.id, bonus);
		handler.giveHeroBonus(&grant);
	}
	InfoWindow info;
	info.player = hero.getOwner();
	info.type = EInfoWindowMode::AUTO;
	info.text.appendRawString("Armory Drills: %s trains with the town garrison. +%d Attack and Defense for the next battle, or until the week ends.");
	info.text.replaceTextID(hero.getNameTextID());
	info.text.replaceNumber(bonuses.front().val);
	handler.sendAndApply(info);
}

void serveTownAtDawn(CGameHandler & handler, const CGTownInstance & town)
{
	for(const auto * hero : {town.getVisitingHero(), town.getGarrisonHero()})
		if(hero)
			drillHero(handler, town, *hero);
	for(const auto * hero : {town.getVisitingHero(), town.getGarrisonHero()})
		if(hero)
			holdWarSeminar(handler, town, *hero, true);
	grantPostHorsesAtDawn(handler, town);
}

int64_t ossuaryAllowance(const CGameHandler & handler, const IMarket & market, const CArmedInstance & army)
{
	const auto * town = marketTown(handler, market);
	return town && town->getOwner() == army.getOwner() ? ossuaryRitesRemaining(*town) : 0;
}

newHorizonsSkeletonTransformer::Plan transformerPlan(CGameHandler & handler, const IMarket & market,
	const CArmedInstance & army, const std::vector<SlotID> & slots)
{
	return newHorizonsSkeletonTransformer::plan(army, slots, handler.gameInfo(), ossuaryAllowance(handler, market, army));
}

void spendOssuaryAllowance(CGameHandler & handler, const IMarket & market, int64_t hitPoints)
{
	if(const auto * town = marketTown(handler, market); town && hitPoints > 0)
		spendWeeklyAllowance(handler, *town, ProjectType::OSSUARY_RITES, static_cast<int>(hitPoints));
}
}
