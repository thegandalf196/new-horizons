/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/resistance/ResistanceAttack.h"
#include "../../lib/json/JsonNode.h"

/// The one place tests build the `resistance` block, so a key added to the
/// block is added here and not in every fixture.
namespace resistanceRulesForTests
{
constexpr int PENETRATION_CAP_BASIS_POINTS = 2500;

/// A complete, valid block with an empty effect table.
inline JsonNode block(int penetrationCapBasisPoints = PENETRATION_CAP_BASIS_POINTS)
{
	JsonNode result;
	result["rulesetVersion"].Integer() = resistance::RULES_VERSION;
	result["penetrationCapBasisPoints"].Integer() = penetrationCapBasisPoints;
	result["magicShotReferenceDefense"].Integer() = 12;
	result["effectPenetrationBasisPoints"].Integer() = 2000;
	for(const int floor : {0, 65, 75, 85})
		result["insistentFloorPercentByRank"].Vector().emplace_back(static_cast<int64_t>(floor));
	result["refundDivisor"].Integer() = 200;
	result["effects"].Struct();
	return result;
}

/// Opts the given magic rules in to the Resistance rules.
inline void optIn(JsonNode & magicRules, int penetrationCapBasisPoints = PENETRATION_CAP_BASIS_POINTS)
{
	magicRules["resistance"] = block(penetrationCapBasisPoints);
}

/// The installed rules carry the block; this takes it away, as rules from before it did.
inline void optOut(JsonNode & magicRules)
{
	if(magicRules.isStruct())
		magicRules.Struct().erase("resistance");
}
}
