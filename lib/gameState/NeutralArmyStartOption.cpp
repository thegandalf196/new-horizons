/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../StartInfo.h"
#include "../GameSettings.h"
#include "../mapObjects/NewHorizonsNeutralArmies.h"
#include "../mapping/CMap.h"
#include "../mapping/CMapInfo.h"
#include "../networkPacks/PacksForLobby.h"
#include <stdexcept>

void ExtraOptionsInfo::validateNeutralArmySize() const
{
	if(neutralArmySizePercent && (*neutralArmySizePercent < 1 || *neutralArmySizePercent > 100))
		throw std::runtime_error("Neutral army start percentage must be in [1,100]");
}
void newHorizonsNeutralArmies::applyStartOption(CMap & map, const StartInfo & start)
{
	start.extraOptionsInfo.validateNeutralArmySize();
	if(start.mode == EStartMode::NEW_GAME && !map.battleOnly && start.extraOptionsInfo.neutralArmySizePercent)
		map.overrideGameSetting(EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT,
			JsonNode(*start.extraOptionsInfo.neutralArmySizePercent));
}
