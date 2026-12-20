/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../../lib/json/JsonNode.h"

namespace historicalStarts
{
// A pre-profile capture also predates the separate choices and their version.
inline void removeDevelopmentProfiles(JsonNode & heroes)
{
	auto & starts = heroes["startingSkills"].Struct();
	starts.erase("startingDevelopmentProfiles");
	starts.erase("startingPerksPolicyVersion");
	starts.erase("startingPerkProfiles");
}
}
