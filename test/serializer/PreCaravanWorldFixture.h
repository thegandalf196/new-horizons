/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../../lib/GameSettings.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapObjects/NewHorizonsNeutralCalibration.h"

namespace historicalWorldTest
{
// A marker should be the first unsupported field. Use a plain world before
// injecting it, and require the identical owner to be writable beforehand.
inline void preparePlainWorld(CMap & map)
{
	// Leave the new-game switches absent. An explicit off request is itself versioned.
	JsonNode caravans;
	caravans["enabled"].Bool() = false;
	map.overrideGameSetting(EGameSettings::CARAVANS_RULES, caravans);
	map.overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(false));
	map.overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
	map.overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, JsonNode(JsonMap{}));
	map.overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, JsonNode(JsonMap{}));
	map.overrideGameSetting(EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK, JsonNode(false));
	map.overrideGameSetting(EGameSettings::COMBAT_MORALE_EXTRA_DAMAGE_PERCENT, JsonNode(100));
	map.overrideGameSetting(EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT, JsonNode(100));
	map.overrideGameSetting(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT, JsonNode(100));
	map.overrideGameSetting(EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION,
		newHorizonsNeutralArmies::calibration::disabledSnapshot());
	for(const auto setting : {EGameSettings::COMBAT_HERO_COMMANDS, EGameSettings::HEROES_NEW_HORIZONS,
		EGameSettings::HEROES_NEW_HORIZONS_PERKS, EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
		EGameSettings::HEROES_NEW_HORIZONS_MASTERIES, EGameSettings::CREATURES_NEW_HORIZONS_CATEGORIES,
		EGameSettings::MAGIC_NEW_HORIZONS})
		map.overrideGameSetting(setting, JsonNode());
}
}
