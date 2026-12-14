/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CGameState.h"

template <typename Handler>
void CGameState::validateWorldWriteCompatibility(Handler & h) const
{
	validateMatchOptionsWriteCompatibility(h);
	validateWorldRulesWriteCompatibility(h);
	validateWorldSpecialtiesWriteCompatibility(h);
	validateWorldHeroProgressionWriteCompatibility(h);
	if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_FROZEN)
		&& magicRules.isStruct() && magicRules.Struct().count("creatureAbilities") != 0)
		throw std::runtime_error("Cannot discard captured creature ability rules in an older world format");
	if(h.saving)
	{
		validateNativePilotSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
		validateCommandSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION), h.hasFeature(Handler::Version::NEW_HORIZONS_ESTATES));
		newHorizonsCommand::validateRulesSerialization(heroCommandRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
		newHorizonsElementalAttunement::validateSpellMetadataSerialization(magicRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
		newHorizonsMagic::validateMagicArrowChargeSerialization(magicRules,
			h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
		heroCommands::validateRules(heroCommandRules);
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_TARGETED_COMMANDS)
			&& heroCommands::supportedByRules(heroCommandRules, HeroCommand::FOCUS_FIRE))
			throw std::runtime_error("Cannot discard New Horizons targeted world rules");
	}
	if(h.saving)
		validateOwnedBonusSerialization(BonusSerializationContext::fromHandler(h));
}

template <typename Handler>
void CGameState::validateMatchOptionsWriteCompatibility(Handler & h) const
{
	if(h.saving && leadershipBypass && !h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_BYPASS))
		throw std::runtime_error("Cannot write Leadership bypass to an older save format");
	if(h.saving)
		validateLeadershipModeSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_MODES));
	if(h.saving)
		validateGovernorsOptionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS_OPTION));
	if(h.saving)
		validateDaysMarchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_DAYS_MARCH_OPTION));
	if(h.saving)
		validateCaravansOptionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS_OPTION));
	if(h.saving)
		validateCaravanSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS));
	if(h.saving)
		validateNeutralArmyStartOptionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_START_OPTION));
	if(h.saving)
		validateNeutralArmySizeSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_SIZE));
	if(h.saving)
		validateNeutralLeadershipCalibrationSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION));
	if(h.saving)
		validateRecruitmentGrowthSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_GROWTH));
	if(h.saving)
		replayLog.validateSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_REPLAY_PAYLOAD_VERSIONS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SHARED_CAPTURED_RULES));
}

template <typename Handler>
void CGameState::validateWorldRulesWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateCombatScalarSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_FINAL_LUCK),
			h.hasFeature(Handler::Version::NEW_HORIZONS_MORALE_EXTRA_DAMAGE));
	if(h.saving)
		validateCanonicalSpellClausesSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
	if(h.saving) validatePlagueRulesSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PLAGUEBEARER));
	if(h.saving) validateSylvanTacticsSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_TACTICS));
	if(h.saving) validateCrisisCommandSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CRISIS_COMMAND));
	if(h.saving)
		validateProtectedAdventureMobilitySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
	if(h.saving)
		validateRecruitmentTrainingSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_TRAINING), h.hasFeature(Handler::Version::NEW_HORIZONS_DIPLOMACY_COHORTS));
}

template <typename Handler>
void CGameState::validateWorldSpecialtiesWriteCompatibility(Handler & h) const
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
		validateNewHorizonsRemainingStartSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_START_REPLACEMENTS));
	if(h.saving)
		validateOpportunistSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_OPPORTUNIST));
	if(h.saving)
		validateCrossSchoolFormulaSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CROSS_SCHOOL_FORMULA));
	if(h.saving)
		validateNewHorizonsArtifactManaRegenerationSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_ARTIFACT_MANA_REGENERATION));
	if(h.saving)
		validateNewHorizonsGlyphsOfFearSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GLYPHS_OF_FEAR_AURA));
}

template <typename Handler>
void CGameState::validateWorldHeroProgressionWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNewHorizonsStartingDevelopmentSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES));
	if(h.saving)
		validateNavigationStartSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS));
	if(h.saving)
		validateDefaultCreatureLineSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_DEFAULT_CREATURE_LINE_SUCCESSORS));
	if(h.saving)
		validateNewHorizonsStartingBookSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_BOOK_REPLACEMENTS));
	if(h.saving)
		validateNewHorizonsTravelDayEndSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_WATER_WALK_DAY_END),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FLY_DAY_END));
	if(h.saving)
		validateNewHorizonsCoroniusHolyWrathSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CORONIUS_HOLY_WRATH));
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
		validateExtendSpellSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SPELLCRAFT_TARGET_DURATION));
	if(h.saving)
		validateNewHorizonsSageSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SAGE_GUILD_VISITS));
}
