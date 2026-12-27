/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../StartInfo.h"
#include "../mapping/CMapInfo.h"
#include "../networkPacks/PacksForLobby.h"
#include <stdexcept>

void CGameState::captureDaysMarch()
{
	// Fresh worlds and campaign chapters admit the request once. Loading never re-reads it.
	daysMarchEnabled = scenarioOps->extraOptionsInfo.requestedDaysMarch();
	logGlobal->info("Day's March: %s", daysMarchEnabled ? "on" : "off");
}

void CGameState::captureFogOfWar()
{
	// The campaign screen has no NH Options tab yet, so nobody could switch it off there.
	fogOfWarEnabled = scenarioOps->mode != EStartMode::CAMPAIGN && scenarioOps->extraOptionsInfo.requestedFogOfWar();
	logGlobal->info("Fog of War: %s", fogOfWarEnabled ? "on" : "off");
}
