/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../entities/faction/CTownHandler.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapping/CMap.h"
#include "../networkPacks/PacksForClient.h"

void GameStatePackVisitor::visitNewStructures(NewStructures & pack)
{
	spellPointBonusGraphChanged = true;
	auto * town = gs.getTown(pack.tid);
	for(const auto & id : pack.bid)
	{
		assert(town->getTown()->buildings.at(id) != nullptr);
		town->addBuilding(id);
	}
	town->updateAppearance();
	town->built = pack.built;
	town->recreateBuildingsBonuses();
	if(pack.nextAstrologyWeek)
		gs.nextAstrologyWeek = *pack.nextAstrologyWeek;
	if(pack.bid.contains(BuildingID::FORT) || pack.bid.contains(BuildingID::CITADEL) || pack.bid.contains(BuildingID::CASTLE))
		gs.getMap().refreshGovernorJurisdiction(town->id);
}

void GameStatePackVisitor::visitRazeStructures(RazeStructures & pack)
{
	spellPointBonusGraphChanged = true;
	auto * town = gs.getTown(pack.tid);
	for(const auto & id : pack.bid)
	{
		town->removeBuilding(id);
		town->updateAppearance();
	}
	town->destroyed = pack.destroyed;
	town->recreateBuildingsBonuses();
}
