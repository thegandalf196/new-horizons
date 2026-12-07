/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../IGameSettings.h"
#include "../StartInfo.h"
#include "../json/JsonNode.h"
#include "../mapObjects/GovernorsMatchOption.h"
#include "../mapping/CMap.h"
#include "../mapping/CMapInfo.h"
#include "../networkPacks/PacksForLobby.h"
#include <stdexcept>

bool ExtraOptionsInfo::governorsFromWire(int32_t value)
{
	if(value != 0 && value != 1)
		throw std::runtime_error("Unknown Governors request " + std::to_string(value));
	return value == 1;
}

void ExtraOptionsInfo::validateGovernorsSerialization(bool supported) const
{
	// Absence and On both mean the installed rule, so only Off needs the new field.
	if(!supported && governors && !*governors)
		throw std::runtime_error("A Governors-off request requires format 1190");
}

void CMapInfo::validateGovernorsOptionSerialization(bool supported) const
{
	if(scenarioOptionsOfSave)
		scenarioOptionsOfSave->extraOptionsInfo.validateGovernorsSerialization(supported);
}

void LobbyState::validateGovernorsOptionSerialization(bool supported) const
{
	if(si) si->extraOptionsInfo.validateGovernorsSerialization(supported);
	if(mi) mi->validateGovernorsOptionSerialization(supported);
}

void CGameState::validateGovernorsOptionSerialization(bool supported) const
{
	if(scenarioOps) scenarioOps->extraOptionsInfo.validateGovernorsSerialization(supported);
	if(initialOpts) initialOpts->extraOptionsInfo.validateGovernorsSerialization(supported);
}

void LobbyStartGame::validateGovernorsOptionSerialization(bool supported) const
{
	if(initializedStartInfo)
		initializedStartInfo->extraOptionsInfo.validateGovernorsSerialization(supported);
	if(initializedGameState)
		initializedGameState->validateGovernorsOptionSerialization(supported);
}

namespace newHorizonsGovernors
{
void applyGovernorsRequest(CMap & map, std::optional<bool> request)
{
	if(!request)
		return;
	map.overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(*request));
	map.overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
}

void applyGovernorsStartOption(CMap & map, const StartInfo & start)
{
	if(map.battleOnly || (start.mode != EStartMode::NEW_GAME && start.mode != EStartMode::CAMPAIGN))
		return;
	applyGovernorsRequest(map, start.extraOptionsInfo.governors);
	logGlobal->info("Governors: %s", map.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS) ? "on" : "off");
}
}
