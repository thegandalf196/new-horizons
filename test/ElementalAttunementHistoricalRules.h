/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../lib/json/JsonNode.h"
#include "../lib/filesystem/ResourcePath.h"

/// Installed perk rules with the Elemental Attunement roster and policy 1 that
/// captures before Elemental Tides keep, so historical Attunement tests never
/// see the policy-2 Tides roster.
inline JsonNode elementalAttunementHistoricalRules()
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
	const JsonNode historical(JsonPath::builtin("test/newHorizonsElementalAttunement1Skill"));
	rules["skills"]["new-horizons:elementalRebirth"] = historical["skill"];
	rules["elementalAttunementPolicy"]["version"] = JsonNode(1);
	return rules;
}

/// Installed hero rules with policy-1 Conflux starting perks, matching
/// elementalAttunementHistoricalRules() so historical Attunement tests pass
/// starting-perk validation.
inline JsonNode elementalAttunementHistoricalHeroes(JsonNode heroes)
{
	auto & profiles = heroes["startingSkills"]["startingPerkProfiles"];
	const std::pair<const char *, const char *> replacements[] = {
		{"core:pasis", "new-horizons:elementalRebirth.primalBurst"},
		{"core:thunar", "new-horizons:elementalRebirth.swiftRebirth"},
		{"core:ignissa", "new-horizons:elementalRebirth.elementalAttunement"},
		{"core:monere", "new-horizons:elementalRebirth.elementalAttunement"},
		{"core:erdamon", "new-horizons:elementalRebirth.elementalAttunement"},
		{"core:kalt", "new-horizons:elementalRebirth.elementalAttunement"},
		{"core:inteus", "new-horizons:elementalRebirth.elementalConduit"},
		{"core:aenain", "new-horizons:elementalRebirth.elementalConduit"},
	};
	for(const auto & [heroId, perkId] : replacements)
	{
		if(!profiles.Struct().contains(heroId))
			continue;
		for(auto & entry : profiles[heroId].Vector())
			if(entry["skill"].String() == "new-horizons:elementalRebirth")
				entry["perk"].String() = perkId;
	}
	return heroes;
}

inline JsonNode elementalAttunementHistoricalHeroes()
{
	return elementalAttunementHistoricalHeroes(JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
}
