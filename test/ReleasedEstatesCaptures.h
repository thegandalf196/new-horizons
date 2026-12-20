/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ElementalAttunementHistoricalRules.h"
#include "../lib/GameSettings.h"
#include "../lib/json/JsonNode.h"
#include "../lib/mapping/CMap.h"

namespace testReleasedCaptures
{
/// Installs the hero and perk rules every released save captured before format 1197,
/// without the reinforced machines and Sylvan Tactics 6 of format 1205:
/// Estates policy 2 (core stewards), Clavius's Lord of the Crypts and Elemental Attunement policy 1.
/// Tests that write a fresh match at an older format use this, since newer captures refuse older writers.
inline void useReleasedEstatesAndSpecialties(CMap & map)
{
	JsonNode heroes = elementalAttunementHistoricalHeroes();
	heroes["revisedSpecialties"].Struct().erase("graveProfiteer");
	heroes["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
	heroes.setOverrideFlag(true);
	JsonNode perks = elementalAttunementHistoricalRules();
	perks["estatesPolicyVersion"].Integer() = 2;
	// Reinforced machines and Fleetfoot after Wait came with format 1205.
	perks.Struct().erase("supportMachinePolicy");
	// Handling of Hazardous Beasts and its marker came with format 1212.
	perks.Struct().erase("hazardousBeastsPolicy");
	if(perks.Struct().contains("sylvanTacticsPolicy"))
		perks["sylvanTacticsPolicy"].Integer() = 5;
	perks.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
	JsonNode emptySpecs(JsonMap{});
	emptySpecs.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, std::move(emptySpecs));
}
}
