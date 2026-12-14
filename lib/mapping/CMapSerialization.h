/*
 * CMapSerialization.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CMap.h"

template <typename Handler>
inline void CMap::serialize(Handler &h)
{
	validateMapTownWriteCompatibility(h);
	validateMapRulesWriteCompatibility(h);
	validateMapSpecialtiesWriteCompatibility(h);
	validateMapHeroAndBonusWriteCompatibility(h);

	serializeMapFields(h);
	serializeMapExtensions(h);
	validateMapGovernorsAfterRead(h);
}

template <typename Handler>
void CMap::validateMapTownWriteCompatibility(Handler & h) const
{
	if(h.saving)
	{
		validateTownDevelopmentSerialization(
			h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS));
		validateGovernorFoundrySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES));
		validateGovernorExpansionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION) + h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS));
		validateGovernorProjectTracksSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS));
		validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
		validateGovernorAdministrationSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
	}
	if(h.saving)
		validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
}

template <typename Handler>
void CMap::validateMapRulesWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNativePilotSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
	if(h.saving)
		validateCommandSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION), h.hasFeature(Handler::Version::NEW_HORIZONS_ESTATES));
	if(h.saving)
		newHorizonsNeutralArmies::validateSerialization(getSettings(), h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_SIZE));
	if(h.saving)
		newHorizonsNeutralArmies::calibration::validateSerialization(getSettings(), h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION));
	if(h.saving)
		newHorizonsRecruitmentGrowth::validateSerialization(getSettings(), h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_GROWTH));
	if(h.saving)
		validateCombatScalarSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_FINAL_LUCK),
			h.hasFeature(Handler::Version::NEW_HORIZONS_MORALE_EXTRA_DAMAGE));
	if(h.saving)
		validateCanonicalSpellClausesSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
	if(h.saving) validateSylvanTacticsSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_TACTICS));
	if(h.saving) validateCrisisCommandSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CRISIS_COMMAND));
	if(h.saving)
		validateProtectedAdventureMobilitySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
	if(h.saving)
		validatePlagueRulesSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PLAGUEBEARER));
	if(h.saving)
		validateRecruitmentTrainingSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_TRAINING), h.hasFeature(Handler::Version::NEW_HORIZONS_DIPLOMACY_COHORTS));
}

template <typename Handler>
void CMap::validateMapSpecialtiesWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNewHorizonsFrailtySpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_FRAILTY_SPECIALTIES));
	if(h.saving)
		validateNewHorizonsAenainFrailtySpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_AENAIN_FRAILTY_SPECIALTY));
	if(h.saving)
		validateNewHorizonsDefensiveStartSpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_DEFENSIVE_START_SPECIALTIES));
	if(h.saving)
		validateNewHorizonsOffensiveStartSpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_OFFENSIVE_START_SPECIALTIES));
	if(h.saving)
		validateNewHorizonsRemainingSpellSpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_SPELL_SPECIALTIES));
	if(h.saving)
		validateNewHorizonsArtifactManaRegenerationSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_ARTIFACT_MANA_REGENERATION));
	if(h.saving)
		validateNewHorizonsGlyphsOfFearSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GLYPHS_OF_FEAR_AURA));
	if(h.saving)
		validateNewHorizonsLighthouseSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LIGHTHOUSE_DEPARTURE));
	if(h.saving)
		validateNewHorizonsNecromancyPolicySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SKELETON_NECROMANCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_NECROMANCY_POLICY_V2));
	if(h.saving)
		validateNewHorizonsWeightedPerkSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES),
			h.hasFeature(Handler::Version::NEW_HORIZONS_R2_PERK_OFFERS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_STRICT_PERK_PROGRESSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
	if(h.saving)
		validateNewHorizonsDruidSpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES));
	if(h.saving)
		validateNewHorizonsSpecialtySerialization(
			newHorizonsHeroes::SpecialtySerializationContext::fromHandler(h));
	if(h.saving)
		validateNewHorizonsBottomlessMindSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_BOTTOMLESS_MIND));
	if(h.saving)
		validateNewHorizonsMasterSpellwardSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_MASTER_SPELLWARD));
	if(h.saving)
		validateNewHorizonsStartingDevelopmentSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES));
	if(h.saving)
		validateNewHorizonsRemainingStartSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_START_REPLACEMENTS));
	if(h.saving)
		validateNewHorizonsTravelDayEndSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_WATER_WALK_DAY_END),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FLY_DAY_END));
}

template <typename Handler>
void CMap::validateMapHeroAndBonusWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNewHorizonsCoroniusHolyWrathSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CORONIUS_HOLY_WRATH));
	if(h.saving)
		validateNewHorizonsStartingBookSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_BOOK_REPLACEMENTS));
	if(h.saving)
		validateNavigationStartSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS));
	if(h.saving)
		validateDefaultCreatureLineSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_DEFAULT_CREATURE_LINE_SUCCESSORS));
	if(h.saving)
		validateNewHorizonsThantReanimateSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_THANT_REANIMATE));
	if(h.saving)
		validateNewHorizonsHasteSpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_HASTE_SPECIALTIES));
	if(h.saving)
		validateNewHorizonsMagnateSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_MAGNATE));
	if(h.saving)
		validateNewHorizonsProspectorSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PROSPECTOR));
	if(h.saving)
		validateNewHorizonsScholarSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LEARNING_SCHOLAR));
	if(h.saving)
		validateNewHorizonsRecruitersContactsSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITERS_CONTACTS));
	if(h.saving)
		validateNewHorizonsLegendaryReputationSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LEGENDARY_REPUTATION));
	if(h.saving)
		validateNewHorizonsSageSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SAGE_GUILD_VISITS));
	if(h.saving)
		validateOwnedBonusSerialization(BonusSerializationContext::fromHandler(h));
}

template <typename Handler>
void CMap::serializeMapFields(Handler & h)
{
	h & static_cast<CMapHeader&>(*this);
	h & triggeredEvents; //from CMapHeader
	h & rumors;
	h & allowedSpells;
	h & allowedAbilities;
	h & allowedArtifact;
	h & events;
	h & grailPos;
	h & artInstances;

	if (h.saving)
		h & heroesPool;
	else
	{
		std::vector<std::shared_ptr<CGHeroInstance> > poolFromSave;
		h & poolFromSave;
		deserializeHeroPool(poolFromSave);
	}

	//TODO: viccondetails
	h & terrain;
	h & guardingCreaturePositions;

	h & objects;
	h & heroesOnMap;

	h & teleportChannels;
	h & towns;
	h & artInstances;

	// static members
	h & obeliskCount;
	h & obelisksVisited;
	h & townMerchantArtifacts;
	h & instanceNames;
	h & *gameSettings;
	if(!h.saving)
		newHorizonsTowns::validateMapSpecializations(*this,
			h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS));
	h & uidCounter;
}

template <typename Handler>
void CMap::serializeMapExtensions(Handler & h)
{
	if(h.hasFeature(Handler::Version::SCRIPT_VARIABLES))
	{
		h & scriptVariables;
		h & scriptVariableDefinitions;
		h & scriptSource;
	}
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS))
	{
		h & protectedAdventureMobilityTiles;
		if(!h.saving)
			validateProtectedAdventureMobilitySerialization(true);
	}
	else if(!h.saving)
		protectedAdventureMobilityTiles.clear();
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS))
	{
		h & governorJurisdiction;
		h & governorAdministration;
	}
	else if(!h.saving)
	{
		governorJurisdiction = {};
		governorAdministration = {};
	}
}

template <typename Handler>
void CMap::validateMapGovernorsAfterRead(Handler & h) const
{
	if(!h.saving)
	{
		validateGovernorFoundrySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES));
		validateGovernorExpansionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION) + h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS));
		validateGovernorProjectTracksSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS));
		validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
		validateGovernorAdministrationSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
	}
	if(!h.saving)
		validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
}
