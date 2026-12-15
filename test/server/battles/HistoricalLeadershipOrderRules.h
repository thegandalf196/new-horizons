/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/json/JsonNode.h"

/// Finite Command v4 before Formation Rating. Preserve the complete supported
/// profile when checking Leadership formulas and issuance-time resource costs.
inline JsonNode historicalLeadershipOrderRules()
{
	const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
	auto rules = file["combat"]["heroCommands"];
	rules.Struct().erase("warfarePolicyVersion");
	rules.Struct().erase("formationRating");
	rules["commandResourcePolicyVersion"].Integer() = 1;
	auto & commands = rules["commands"];
	auto & feint = commands["feint"]["effects"]["retaliationDamageReductionPercent"];
	feint.Struct().erase("formationRating");
	feint["leadership"].Float() = 0.015;
	auto & vanguard = commands["vanguard"]["duration"];
	vanguard.Struct().erase("formationRatingPerRound");
	vanguard["leadershipPerRound"].Integer() = 750;
	auto & wind = commands["secondWind"]["effects"]["additionalActivationDamagePercent"];
	wind.Struct().erase("formationRating");
	wind.Struct().erase("cap");
	wind["attack"].Integer() = 0;
	wind["defense"].Integer() = 0;
	heroCommands::validateRules(rules);
	return rules;
}
