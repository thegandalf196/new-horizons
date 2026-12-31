/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "FocusFireFixture.h"
#include "../../hero/HistoricalCapabilityRules.h"
#include "../../hero/HistoricalHeroEpochFixture.h"

namespace historicalOrderTest
{
/// Today's stances and Orders with the hero, capability and perk rules that saved games of the Hero Luck
/// format carry. Their Command and Divine Mandate perks are not those of today.
inline void install(CMap & map)
{
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
		historicalHeroFixture::rules(ESerializationVersion::NEW_HORIZONS_HERO_LUCK));
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, historicalCapabilityRulesV4());
	JsonNode perks(JsonPath::builtin("test/newHorizonsHistoricalHeroLuckPerks"));
	perks["commandPolicyVersion"].Integer() = 1;
	perks.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
}
}

class HistoricalOrderFixture : public HeroCommandFixture
{
protected:
	bool historicalPerks = true;

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		if(useCommands && historicalPerks)
			historicalOrderTest::install(*loaded);
	}
};
