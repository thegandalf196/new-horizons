/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsCommandAdmission.h"
#include "NewHorizonsCapabilityRules.h"

namespace newHorizonsHeroes
{

void validateCommandOverrides(const JsonNode & overrides)
{
	validateArmyCommandSerialization(overrides["heroes"]["newHorizonsCapabilities"]);
}

void validateCommandCrossover(const JsonNode & hero)
{
	validateArmyCommandSerialization(hero["capabilityRules"]);
	const auto rules = capturedCommandRules(hero["capabilityRules"]);
	CommandState::fromJson(hero["commandProgression"], rules).validate(rules);
}
}
