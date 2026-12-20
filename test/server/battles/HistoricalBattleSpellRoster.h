/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../spells/HistoricalCrusadeRules.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/spells/NewHorizonsMagic.h"

namespace historicalBattleSpells
{
inline void useOriginalStartingBooks(CMap & map)
{
	// New Horizons starting books contain spells that do not exist in the first two spell rosters.
	JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
	heroes["startingSkills"].Struct().erase("startingBookReplacements");
	heroes.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroes);
}

inline JsonNode versionOne(CMap & map)
{
	useOriginalStartingBooks(map);
	auto rules = historicalMagicV1Rules();
	std::erase_if(rules["spells"].Struct(), [](const auto & row)
	{
		return row.first.starts_with(GameConstants::NEW_HORIZONS_MOD_SCOPE + ':');
	});
	return rules;
}

inline JsonNode savedRoster(CMap & map, int version)
{
	if(version == newHorizonsMagic::CURRENT_RULESET_VERSION)
		return JsonNode(JsonPath::builtin("config/newHorizonsMagic"));
	if(version == newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION)
		useOriginalStartingBooks(map);
	auto rules = version == newHorizonsMagic::RULESET_VERSION ? versionOne(map)
		: historicalCrusadeRules(JsonNode(JsonPath::builtin("config/newHorizonsMagic")), version);
	rules.setOverrideFlag(true);
	return rules;
}
}
