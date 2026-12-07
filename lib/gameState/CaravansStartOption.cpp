/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../StartInfo.h"
#include "../mapping/CMapInfo.h"
#include "../networkPacks/PacksForLobby.h"
#include <stdexcept>

// The world keeps its captured rule in caravans::Settings::enabled, which every
// caravan format already carries. Only the new-game request needs format 1192.

void ExtraOptionsInfo::validateCaravansSerialization(bool supported) const
{
	// Absence and on both mean the installed rule, so only an off request needs the field.
	if(!supported && !requestedCaravans())
		throw std::runtime_error("A Caravans-off request requires format 1192");
}

void CMapInfo::validateCaravansOptionSerialization(bool supported) const
{
	if(scenarioOptionsOfSave)
		scenarioOptionsOfSave->extraOptionsInfo.validateCaravansSerialization(supported);
}

void LobbyState::validateCaravansOptionSerialization(bool supported) const
{
	if(si) si->extraOptionsInfo.validateCaravansSerialization(supported);
	if(mi) mi->validateCaravansOptionSerialization(supported);
}

void CGameState::validateCaravansOptionSerialization(bool supported) const
{
	if(scenarioOps) scenarioOps->extraOptionsInfo.validateCaravansSerialization(supported);
	if(initialOpts) initialOpts->extraOptionsInfo.validateCaravansSerialization(supported);
}

void LobbyStartGame::validateCaravansOptionSerialization(bool supported) const
{
	if(initializedStartInfo)
		initializedStartInfo->extraOptionsInfo.validateCaravansSerialization(supported);
	if(initializedGameState)
		initializedGameState->validateCaravansOptionSerialization(supported);
}
