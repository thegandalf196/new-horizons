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
