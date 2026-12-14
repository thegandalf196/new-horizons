/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../nativeRules/PreparedPilotRules.h"
#include <algorithm>
#include "NewHorizonsPassiveSpecialtyRules.h"
#include "NewHorizonsGenieSage.h"
#include "NewHorizonsSpecialtySerialization.h"
#include "NewHorizonsOrdinaryCreatureSpecialties.h"
#include "NewHorizonsForestAmbush.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsChosenSpecialties.h"
#include "NewHorizonsLearningExchangeSpecialties.h"
#include "NewHorizonsSwampSeer.h"
#include "NewHorizonsReclaimer.h"
#include "NewHorizonsManaLeeches.h"
#include "NewHorizonsSerpentsEmbrace.h"
#include "NewHorizonsGhostSpecialty.h"
#include "NewHorizonsParalyzingGaze.h"
#include "NewHorizonsPetrifyingBlood.h"
#include "NewHorizonsLivingInferno.h"
#include "NewHorizonsAerialSupremacy.h"
#include "NewHorizonsDreadCavalry.h"
#include "NewHorizonsRevisedSpecialties.h"
#include "NewHorizonsNecropolisCombatSpecialties.h"
#include "NewHorizonsDungeonSpecialties.h"
#include "NewHorizonsStrongholdSpecialties.h"
#include "NewHorizonsFortressSerialization.h"
#include "NewHorizonsConfluxSpecialties.h"

namespace newHorizonsHeroes
{
void validateCapturedSpecialtiesSerialization(const JsonNode & development,
	const SpecialtySerializationContext & context, bool pilotOverrideFragments)
{
	if(!pilotOverrideFragments)
		nativeRules::validatePilotCreatures(development, context.nativeRulesRedesign);
	else
	{
		JsonNode raw;
		raw["heroes"]["newHorizons"] = development;
		nativeRules::validatePilotOverrides(raw, context.nativeRulesRedesign);
		// A raw overlay containing only the new child need not repeat its
		// inherited Additional Specialties parent. Other fields keep their guards.
		const auto & additional = development["additionalSpecialties"];
		if(additional.isStruct() && additional.Struct().contains("preparedCreatureSpecialties")
			&& std::all_of(additional.Struct().begin(), additional.Struct().end(), [](const auto & entry)
			{ return entry.first == "preparedCreatureSpecialties" || entry.first == "version"; }))
		{
			JsonNode otherFields = development;
			otherFields.Struct().erase("additionalSpecialties");
			validateCapturedSpecialtiesSerialization(otherFields, context, true);
			return;
		}
	}
	validateIndividualSpecialtiesSerialization(development, context.fortuneAndArcane,
		context.individualRiders, context.schoolSpellcraft, context.additional, context.recovery);
	validateLearningExchangeSpecialtiesSerialization(development, context.remainingRiders);
	validateSwampSeerSerialization(development, context.remainingRiders);
	validateReclamationSpecialtySerialization(development, context.remainingRiders);
	validateChosenSpecialtiesSerialization(development, context.chosenSpecialties);
	validateManaLeechesSerialization(development, context.manaLeeches);
	validateSerpentsEmbraceSerialization(development, context.serpentsEmbrace);
	validateGhostSpecialtySerialization(development, context.ghostSpecialty);
	validateParalyzingGazeSerialization(development, context.paralyzingGaze);
	validateForestAmbushSerialization(development, context.forestAmbush);
	validatePetrifyingBloodSerialization(development, context.petrifyingBlood);
	validateLivingInfernoSerialization(development, context.livingInferno);
	validateAerialSupremacySerialization(development, context.aerialSupremacy);
	validateDreadCavalrySerialization(development, context.dreadCavalry);
	validateGenieSageSerialization(development, context.genieSage);
	validateRevisedSpecialtiesSerialization(development);
	if(!context.necropolisSpecialties && requiresNecropolisSpecialtyFormat(development))
		throw std::runtime_error("Captured Necropolis specialties require the Necropolis save format");
	if(!context.preciseDamagePremium && requiresStrongholdSpecialtyFormat(development))
		throw std::runtime_error("Stronghold specialties require their captured save format");
	if(!context.dungeonSpecialties && requiresDungeonSpecialtyFormat(development))
		throw std::runtime_error("Dungeon specialties require their captured save format");
	if(!context.fortressSpecialties && requiresFortressSpecialtyFormat(development))
		throw std::runtime_error("Fortress specialties require their captured save format");
	if(!context.confluxSpecialties && requiresConfluxSpecialtyFormat(development))
		throw std::runtime_error("Captured Conflux rules require the Conflux save format");
	validateOrdinaryCreatureSpecialtiesSerialization(development, context.ordinaryCreatureSpecialties);
	validatePassiveSpecialtySerialization(development, context.nativeRulesRedesign);
	validateOrdinaryCreatureExtensionsSerialization(development, context.adjacencyFilters);
	validateOrdinaryCreaturePolicyExtensionsSerialization(development, context.ordinaryCreaturePolicyExtensions);
	validateOrdinaryRangedSpecialtiesSerialization(development, context.ordinaryRangedSpecialties);
	validateOrdinaryMaintenanceSpecialtiesSerialization(development, context.ordinaryMaintenanceSpecialties);
	validateOrdinaryMachineSpecialtiesSerialization(development, context.ordinaryMachineSpecialties);
	validateOrdinaryCombatSpecialtiesSerialization(development, context.ordinaryCombatSpecialties);
	validateExtendedOrdinarySpecialtiesSerialization(development, context.extendedOrdinarySpecialties);
}

void validateCurrentSpecialtyRules(const JsonNode & development)
{
	SpecialtySerializationContext current;
	current.fortuneAndArcane = true;
	current.individualRiders = true;
	current.schoolSpellcraft = true;
	current.additional = true;
	current.recovery = true;
	current.remainingRiders = true;
	current.chosenSpecialties = true;
	current.manaLeeches = true;
	current.necropolisSpecialties = true;
	current.confluxSpecialties = true;
	current.serpentsEmbrace = true;
	current.ghostSpecialty = true;
	current.paralyzingGaze = true;
	current.forestAmbush = true;
	current.petrifyingBlood = true;
	current.livingInferno = true;
	current.aerialSupremacy = true;
	current.dreadCavalry = true;
	current.genieSage = true;
	current.dungeonSpecialties = true;
	current.preciseDamagePremium = true;
	current.spellGroupChronology = true;
	current.resistanceBonuses = true;
	current.magicShotAndGrounding = true;
	current.fortressSpecialties = true;
	current.ordinaryCreatureSpecialties = true;
	current.adjacencyFilters = true;
	current.ordinaryCreaturePolicyExtensions = true;
	current.ordinaryRangedSpecialties = true;
	current.ordinaryMaintenanceSpecialties = true;
	current.ordinaryMachineSpecialties = true;
	current.ordinaryCombatSpecialties = true;
	current.extendedOrdinarySpecialties = true;
	current.nativeRulesRedesign = true;
	validateCapturedSpecialtiesSerialization(development, current);
}

void copyCapturedIndividualSpecialties(JsonNode & target, const JsonNode & source)
{
	for(const auto key : {"individualSpecialties", "schoolSpellcraftSpecialties", "additionalSpecialties",
		"chosenSpecialties", "recoverySpecialties", "learningExchangeSpecialties", "swampSeerSpecialty",
		"reclamationSpecialty", "ghostSpecialty", "petrifyingBloodSpecialty", "livingInfernoSpecialty", "dreadCavalrySpecialty", "genieSageSpecialties",
		"revisedSpecialties"})
		if(source.Struct().contains(key))
			target[key] = source[key];
}

}
