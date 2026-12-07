/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../StartInfo.h"
#include "../mapping/CMapInfo.h"
#include "../networkPacks/PacksForLobby.h"
#include <stdexcept>

void ExtraOptionsInfo::validateDaysMarchSerialization(bool supported) const
{
	// Absence is on, so only an off request needs the new field.
	if(!supported && !requestedDaysMarch())
		throw std::runtime_error("Day's March off requires format 1191");
}

void CMapInfo::validateDaysMarchSerialization(bool supported) const
{
	if(scenarioOptionsOfSave)
		scenarioOptionsOfSave->extraOptionsInfo.validateDaysMarchSerialization(supported);
}

void LobbyState::validateDaysMarchSerialization(bool supported) const
{
	if(si) si->extraOptionsInfo.validateDaysMarchSerialization(supported);
	if(mi) mi->validateDaysMarchSerialization(supported);
}

void CGameState::validateDaysMarchSerialization(bool supported) const
{
	if(!supported && !daysMarchEnabled)
		throw std::runtime_error("Cannot write Day's March off to an older save format");
	if(scenarioOps) scenarioOps->extraOptionsInfo.validateDaysMarchSerialization(supported);
	if(initialOpts) initialOpts->extraOptionsInfo.validateDaysMarchSerialization(supported);
}

void LobbyStartGame::validateDaysMarchSerialization(bool supported) const
{
	if(initializedStartInfo)
		initializedStartInfo->extraOptionsInfo.validateDaysMarchSerialization(supported);
	if(initializedGameState)
		initializedGameState->validateDaysMarchSerialization(supported);
}

void CGameState::captureDaysMarch()
{
	// Fresh worlds and campaign chapters admit the request once. Loading never re-reads it.
	daysMarchEnabled = scenarioOps->extraOptionsInfo.requestedDaysMarch();
	logGlobal->info("Day's March: %s", daysMarchEnabled ? "on" : "off");
}
