/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/json/JsonNode.h"

// Only for already learned Haste in historical hero-action tests.
// Keep the current acquisition policy, costs and all unrelated spell rows.
inline JsonNode historicalHasteMagicRules()
{
	JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	magic["spells"]["core:haste"].Struct().erase("heroAccess");
	magic.setOverrideFlag(true);
	return magic;
}
