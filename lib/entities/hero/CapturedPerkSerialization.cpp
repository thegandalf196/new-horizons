/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsPerkState.h"

namespace newHorizonsHeroes
{
void PerkState::validateSerializationTarget(const std::function<bool(ESerializationVersion)> & supported) const
{
	const auto & rules = getRules();
	newHorizonsCommand::validateRulesSerialization(rules, supported(ESerializationVersion::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
	newHorizonsElementalAttunement::validatePolicySerialization(rules, supported(ESerializationVersion::NEW_HORIZONS_NATIVE_RULES_REDESIGN),
		supported(ESerializationVersion::NEW_HORIZONS_ELEMENTAL_TIDES));
	validateSylvanTacticsSerialization(rules, supported(ESerializationVersion::NEW_HORIZONS_SYLVAN_TACTICS));
	std::optional<ValidatedPerkRules> uncaptured;
	if(!capturedRules) uncaptured.emplace(rules);
	const auto & admitted = capturedRules ? capturedRules->admitted() : *uncaptured;
	validateSelections();
	validateCrisisCommandProfileSerialization(rules, supported(ESerializationVersion::NEW_HORIZONS_CRISIS_COMMAND));
	admitted.validateWeightedSerialization(supported(ESerializationVersion::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES),
		supported(ESerializationVersion::NEW_HORIZONS_R2_PERK_OFFERS), supported(ESerializationVersion::NEW_HORIZONS_STRICT_PERK_PROGRESSION),
		supported(ESerializationVersion::NEW_HORIZONS_OPTIONAL_QUICK_STUDY), supported(ESerializationVersion::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
	newHorizonsNecromancy::validatePolicy(rules);
}
}
