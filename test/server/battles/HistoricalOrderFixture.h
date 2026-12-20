/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "FocusFireFixture.h"
#include "../../hero/HistoricalCapabilityRules.h"
#include "../../hero/HistoricalHeroEpochFixture.h"

namespace historicalOrderTest
{
// As in DamageCacheAdmissionTest, finite Orders require the corresponding
// hero and perk captures so the battle can initialize its Command resources.
inline void install(CMap & map, JsonNode rules)
{
	rules["commandResourcePolicyVersion"].Integer() = 1;
	heroCommands::validateRules(rules);
	map.overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, rules);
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
	HistoricalOrderFixture()
	{
		useRevisedOrders = false;
	}

	void mapLoaded(CMap * loaded) override
	{
		if(!useCommands || useRevisedOrders)
		{
			HeroCommandFixture::mapLoaded(loaded);
			return;
		}

		// Protect and Flank belong to the original eight-Order roster.
		TinyMapGameTest::mapLoaded(loaded);
		const JsonNode file(JsonPath::builtin("config/newHorizonsCombatV3"));
		historicalOrderTest::install(*loaded, file["combat"]["heroCommands"]);
	}
};

class HistoricalFocusPreparationFixture : public FocusFireFixture
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		// Exercise standalone Focus Fire preparation on the three-Order v3 roster.
		// Only the canonical roster supports an issued v3 mark for the whole round.
		const JsonNode file(JsonPath::builtin("config/newHorizonsCombatV2"));
		auto rules = file["combat"]["heroCommands"];
		rules["rulesetVersion"].Integer() = heroCommands::ORDERS_ONLY_RULESET_VERSION;
		for(const auto * key : {"advance", "aggressive", "defensive"})
			rules["commands"].Struct().erase(key);
		rules["commands"]["focusFire"]["effects"]["rangedDamagePercent"]["base"].Integer() = focusBase;
		ASSERT_FALSE(heroCommands::isCanonicalRules(rules));
		historicalOrderTest::install(*loaded, rules);
	}
};
