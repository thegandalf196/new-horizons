/*
 * PinnedStartingPerks.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"

#include <stdexcept>

/// Installed hero rules whose authored starts name only perks active in a pinned
/// historical perk registry. Hero rule validation rejects a start the registry
/// lacks or offers above Basic (the Consecrated Arms and Demonic Gating starts
/// postdate those captures), so such a start returns to the first active Basic
/// perk of the same Skill.
inline JsonNode heroesForPinnedPerks(const JsonNode & perks, JsonNode heroes)
{
	const auto basic = [&perks](const std::string & skill, const std::string & perk)
	{
		for(const auto & row : perks["skills"][skill]["perks"].Vector())
			if(row["id"].String() == perk)
				return row["requires"].String() == "basic" && row["effect"]["status"].String() == "active";
		return false;
	};
	for(auto & [hero, choices] : heroes["startingSkills"]["startingPerkProfiles"].Struct())
		for(auto & choice : choices.Vector())
		{
			const auto & skill = choice["skill"].String();
			if(basic(skill, choice["perk"].String()))
				continue;
			bool replaced = false;
			for(const auto & row : perks["skills"][skill]["perks"].Vector())
				if(row["requires"].String() == "basic" && row["effect"]["status"].String() == "active")
				{
					choice["perk"] = row["id"];
					replaced = true;
					break;
				}
			if(!replaced)
				throw std::runtime_error("Pinned perk registry has no Basic perk for the start of " + hero);
		}
	// A complete hero document: never merge it back over the installed starts.
	heroes.setOverrideFlag(true);
	return heroes;
}

inline JsonNode heroesForPinnedPerks(const JsonNode & perks)
{
	return heroesForPinnedPerks(perks, JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
}
