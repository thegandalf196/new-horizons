/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../lib/GameSettings.h"
#include "../lib/json/JsonNode.h"
#include "../lib/mapping/CMap.h"

namespace testReleasedCaptures
{
/// Installs the hero and perk rules every released save captured before format 1197:
/// Estates policy 2 (core stewards) and Clavius's Lord of the Crypts. Tests that write
/// a fresh match at an older format use this, since newer captures refuse older writers.
inline void useReleasedEstatesAndSpecialties(CMap & map)
{
	JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
	heroes["revisedSpecialties"].Struct().erase("graveProfiteer");
	heroes["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
	heroes.setOverrideFlag(true);
	JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
	perks["estatesPolicyVersion"].Integer() = 2;
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
}
}
