/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../../../lib/IGameSettings.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/mapping/CMap.h"
#include <gtest/gtest.h>

inline void installHistoricalOffensiveDrills(CMap * map)
{
	// Original Basic row from 9b5fe8b47c. The V5 slot modifier reads this ID.
	constexpr char row[] = R"JSON({
		"id": "new-horizons:authority.offensiveDrills", "name": "Offensive Drills",
		"requires": "basic", "description": "Creatures occupying Core slots gain +2 Creature Attack.",
		"effect": {"status": "active", "description": "Creatures occupying Core slots gain +2 Creature Attack.",
			"parameters": {"slotGrades": ["core"], "creatureAttack": 2}}
	})JSON";
	JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
	auto & basic = perks["skills"]["new-horizons:authority"]["perks"].Vector().at(0);
	ASSERT_EQ(basic["id"].String(), "new-horizons:authority.massedRanks");
	basic = JsonNode(row, sizeof(row) - 1, "HistoricalOffensiveDrills");
	perks.setOverrideFlag(true);
	map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
}
