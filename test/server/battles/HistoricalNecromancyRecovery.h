/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once
#include "HistoricalLeadershipOrderRules.h"
#include "HistoricalOrderFixture.h"
#include "HistoricalNecromancy087Fixture.h"
#include "HistoricalNecromancyFixture.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancyPolicy.h"

namespace necromancyRecoveryTest
{
enum class Capture { UNVERSIONED, V1, V2 };

/// The recovery and delivery fixtures share the finite Command roster.
/// Keep the captured Necromancy branch separate from the other 30 skills.
inline void install(CMap & map, Capture variant)
{
	historicalOrderTest::install(map, historicalLeadershipOrderRules());
	auto rules = map.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS);
	const bool v2 = variant == Capture::V2;
	auto source = v2 ? JsonNode(JsonPath::builtin("config/newHorizonsPerks"))
		: variant == Capture::V1 ? necromancy087Test::rules() : necromancyTest::historicalRules();
	if(v2)
	{
		// The v2 policy in f86a363b65 and the installed v4 share every coefficient.
		ASSERT_EQ(source["necromancyPolicy"]["version"].Integer(), 4);
		source["necromancyPolicy"]["version"].Integer() = 2;
		for(auto & perk : source["skills"][newHorizonsNecromancy::SKILL_ID]["perks"].Vector())
			if(perk["id"].String() == newHorizonsNecromancy::LORD_OF_THE_DEAD_ID)
				perk["effect"].Struct().erase("parameters");
	}
	rules["skills"][newHorizonsNecromancy::SKILL_ID] = source["skills"][newHorizonsNecromancy::SKILL_ID];
	if(variant == Capture::UNVERSIONED)
		rules.Struct().erase(newHorizonsNecromancy::POLICY_KEY);
	else
		rules["necromancyPolicy"] = source["necromancyPolicy"];
	rules.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, rules);
}
}
