/*
 * GameSettings.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "mapObjects/TownDevelopment.h"
#include "mapObjects/TownSpecialization.h"

#include "IGameSettings.h"
#include "mapObjects/NewHorizonsNeutralArmies.h"
#include "mapObjects/NewHorizonsNeutralCalibration.h"
#include "mapObjects/NewHorizonsRecruitmentGrowth.h"
#include "pathfinder/NewHorizonsLighthouse.h"
#include "json/JsonNode.h"
#include "entities/hero/NewHorizonsHeroRules.h"
#include "spells/NewHorizonsMagic.h"
#include "entities/hero/NewHorizonsCapabilityRules.h"
#include "entities/hero/NewHorizonsCommandAdmission.h"
#include "battle/NewHorizonsPlague.h"
#include "entities/hero/NewHorizonsPerkRules.h"
#include "entities/hero/NewHorizonsNecromancyPolicy.h"
#include "pathfinder/NewHorizonsProtectedMobility.h"
#include <optional>

class DLL_LINKAGE GameSettings final : public IGameSettings, boost::noncopyable
{
	struct SettingOption
	{
		EGameSettings setting;
		std::string group;
		std::string key;
	};

	static constexpr int32_t OPTIONS_COUNT = static_cast<int32_t>(EGameSettings::OPTIONS_COUNT);
	static const std::vector<SettingOption> settingProperties;

	// contains base settings, like those defined in base game or mods
	std::array<JsonNode, OPTIONS_COUNT> baseSettings;
	// contains settings that were overriden, in map or in random map template
	std::array<JsonNode, OPTIONS_COUNT> overridenSettings;
	// An explicit null versioned context differs from an absent override.
	bool magicOverridePresent = false;
	bool heroCommandsOverridePresent = false;
	// for convenience / performance, contains actual settings - combined version of base and override settings
	std::array<JsonNode, OPTIONS_COUNT> actualSettings;

	// converts all existing overrides into a single json node for serialization
	JsonNode getAllOverrides() const;
	void loadSavedOverrides(const JsonNode & input);
	JsonNode perkSerializationContext(const JsonNode & overrides) const;
	void validateSpecialtyOverrideSerialization(const JsonNode & overrides,
		const newHorizonsHeroes::SpecialtySerializationContext & context) const;

public:
	void validateCommandSerialization(bool supported, bool leadershipSupported = false, bool fourOfferSupported = false, bool estatesSupported = false) const
	{
		auto overrides = getAllOverrides();
		overrides["heroes"]["newHorizonsPerks"] = perkSerializationContext(overrides);
		newHorizonsHeroes::validateCommandOverrides(overrides, supported, leadershipSupported, fourOfferSupported, estatesSupported);
	}
	static void validateCombatScalarOverrides(const JsonNode & input, bool finalLuckSupported, bool moraleSupported);
	static void validateGovernorOverrides(const JsonNode & input, bool supported, bool tracksSupported = true,
		bool developmentExperienceSupported = true, bool terrainProvisioningSupported = true, int expansionLevel = 2);
	static void validateGovernorResearchOverrides(const JsonNode & input, bool supported);
	void validateCombatScalarSerialization(bool finalLuckSupported, bool moraleSupported) const;
	void validateLegacyTownDevelopmentSerialization() const;
	void validateProtectedAdventureMobilitySerialization(bool supported) const
	{
		newHorizonsProtectedMobility::validateRulesSerialization(getAllOverrides()["magic"]["newHorizons"], supported);
	}
	GameSettings();
	~GameSettings();

	/// Loads settings as 'base settings' that can be overriden
	/// For settings defined in vcmi or in mods
	void loadBase(const JsonNode & input);

	/// Loads setting as an override, for use in maps or rmg templates
	/// undefined behavior if setting was already overriden (TODO: decide which approach is better - replace or append)
	void addOverride(EGameSettings option, const JsonNode & input);

	// loads all overrides from provided json node, for deserialization
	void loadOverrides(const JsonNode &);

	std::optional<JsonNode> getMagicOverride() const;
	JsonNode getFullConfig() const override;
	const JsonNode & getValue(EGameSettings option) const override;
	void validateNewHorizonsHasteSpecialtySerialization(bool supported) const
	{
		newHorizonsHeroes::validateHasteSpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}
	void validateNewHorizonsThantReanimateSerialization(bool supported) const
	{
		newHorizonsHeroes::validateReanimateSpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}
	void validateNewHorizonsFrailtySpecialtySerialization(bool supported) const
	{
		newHorizonsHeroes::validateFrailtySpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsAenainFrailtySpecialtySerialization(bool supported) const
	{
		newHorizonsHeroes::validateAenainFrailtySpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsDefensiveStartSpecialtySerialization(bool supported) const
	{
		newHorizonsHeroes::validateDefensiveStartSpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsOffensiveStartSpecialtySerialization(bool supported) const
	{
		newHorizonsHeroes::validateOffensiveStartSpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsRemainingSpellSpecialtySerialization(bool supported) const
	{
		newHorizonsHeroes::validateRemainingSpellSpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsArtifactManaRegenerationSerialization(bool supported) const
	{
		newHorizonsHeroes::validateArtifactManaRegenerationSerialization(
			getAllOverrides()["heroes"]["newHorizonsCapabilities"], supported);
	}

	void validateNewHorizonsGlyphsOfFearSerialization(bool supported) const
	{
		newHorizonsHeroes::validateGlyphsOfFearSerialization(
			getAllOverrides()["heroes"]["newHorizonsCapabilities"], supported);
	}

	void validateNewHorizonsLighthouseSerialization(bool supported) const
	{
		newHorizonsLighthouse::validateRulesSerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsNecromancyPolicySerialization(bool supportsV1, bool supportsV2) const
	{
		newHorizonsNecromancy::validatePolicySerialization(
			perkSerializationContext(getAllOverrides()), supportsV1, supportsV2);
	}

	void validateNewHorizonsWeightedPerkSerialization(bool supported, bool r2Supported = false, bool strictSupported = false, bool optionalRerollSupported = false, bool passiveFactionSupported = false) const
	{
		newHorizonsHeroes::validateWeightedPerkSerialization(
			perkSerializationContext(getAllOverrides()), supported, r2Supported, strictSupported, optionalRerollSupported, passiveFactionSupported);
	}

	void validateNewHorizonsDruidSpecialtySerialization(bool supported) const
	{
		newHorizonsHeroes::validateDruidSpecialtySerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsSpecialtySerialization(const newHorizonsHeroes::SpecialtySerializationContext & context) const
	{
		newHorizonsHeroes::validateCapturedSpecialtiesSerialization(
			getAllOverrides()["heroes"]["newHorizons"], context);
	}

	void validateNewHorizonsIndividualSpecialtiesSerialization(bool supported, bool ridersSupported = false, bool schoolSupported = false, bool additionalSupported = false, bool recoverySupported = false) const
	{
		validateNewHorizonsSpecialtySerialization({.fortuneAndArcane = supported,
			.individualRiders = ridersSupported, .schoolSpellcraft = schoolSupported,
			.additional = additionalSupported, .recovery = recoverySupported});
	}

	void validateNewHorizonsBottomlessMindSerialization(bool supported) const
	{
		newHorizonsHeroes::validateBottomlessMindSerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsMasterSpellwardSerialization(bool supported) const
	{
		newHorizonsHeroes::validateMasterSpellwardSerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsStartingDevelopmentSerialization(bool supported) const
	{
		newHorizonsHeroes::validateStartingDevelopmentSerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}
	void validateNavigationStartSerialization(bool supported) const
	{
		newHorizonsHeroes::validateNavigationStartSerialization(getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateDefaultCreatureLineSerialization(bool supported) const
	{
		newHorizonsHeroes::validateDefaultCreatureLineSerialization(getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsRemainingStartSerialization(bool supported) const
	{
		newHorizonsHeroes::validateRemainingStartSerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validateNewHorizonsTravelDayEndSerialization(bool waterWalkSupported, bool flySupported) const
	{
		newHorizonsMagic::validateTravelDayEndSerialization(getAllOverrides()["magic"]["newHorizons"], waterWalkSupported, flySupported);
	}

	void validateCanonicalSpellClausesSerialization(bool supported, bool sorcerySupported = false) const
	{
		newHorizonsMagic::validateCanonicalSpellClausesSerialization(getAllOverrides()["magic"]["newHorizons"], supported, sorcerySupported);
	}

	void validateNewHorizonsCoroniusHolyWrathSerialization(bool supported) const
	{
		newHorizonsHeroes::validateCoroniusHolyWrathSerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}

	void validatePlagueRulesSerialization(bool supported) const
	{
		newHorizonsPlague::validateRuleSerialization(getAllOverrides()["magic"]["newHorizons"], supported);
	}

	void validateSylvanTacticsSerialization(bool supported) const
	{
		newHorizonsHeroes::validateSylvanTacticsSerialization(
			perkSerializationContext(getAllOverrides()), supported);
	}

	void validateCrisisCommandSerialization(bool supported) const
	{
		newHorizonsHeroes::validateCrisisCommandProfileSerialization(
			perkSerializationContext(getAllOverrides()), supported);
	}

	void validateNewHorizonsStartingBookSerialization(bool supported) const
	{
		newHorizonsHeroes::validateStartingBookSerialization(
			getAllOverrides()["heroes"]["newHorizons"], supported);
	}


private:
	// Validate the complete effective policy before writing the raw override
	// fragment. The reader keeps its separate normalization/publication path.
	template<typename Handler>
	void validateWrite(const Handler & h, const JsonNode & overrides) const
	{
		validateSylvanTacticsSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_TACTICS));
		const auto perkContext = perkSerializationContext(overrides);
		auto commandContext = overrides;
		commandContext["heroes"]["newHorizonsPerks"] = perkContext;
		newHorizonsHeroes::validateCommandOverrides(commandContext, h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION), h.hasFeature(Handler::Version::NEW_HORIZONS_ESTATES));
		newHorizonsNeutralArmies::validateOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_SIZE));
		newHorizonsNeutralArmies::calibration::validateOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION));
		newHorizonsRecruitmentGrowth::validateOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_GROWTH));
		validateCombatScalarOverrides(overrides,
			h.hasFeature(Handler::Version::NEW_HORIZONS_FINAL_LUCK),
			h.hasFeature(Handler::Version::NEW_HORIZONS_MORALE_EXTRA_DAMAGE));
		newHorizonsMagic::validateCanonicalSpellClausesSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
		newHorizonsHeroes::validateNavigationStartSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS));
		newHorizonsHeroes::validateDefaultCreatureLineSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_DEFAULT_CREATURE_LINE_SUCCESSORS));
		newHorizonsProtectedMobility::validateRulesSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
		newHorizonsMagic::validateTravelDayEndSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_WATER_WALK_DAY_END),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FLY_DAY_END));
		newHorizonsHeroes::validateArtifactManaRegenerationSerialization(overrides["heroes"]["newHorizonsCapabilities"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_ARTIFACT_MANA_REGENERATION));
		newHorizonsHeroes::validateGlyphsOfFearSerialization(overrides["heroes"]["newHorizonsCapabilities"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_GLYPHS_OF_FEAR_AURA));
		newHorizonsPlague::validateRuleSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_PLAGUEBEARER));
		newHorizonsHeroes::validateSylvanTacticsSerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_TACTICS));
		newHorizonsHeroes::validateRosterPolicyFormats(perkContext, overrides["heroes"]["newHorizons"], newHorizonsHeroes::RosterFormatSupport::of(h), true);
		newHorizonsHeroes::validateCrisisCommandProfileSerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_CRISIS_COMMAND));
		newHorizonsHeroes::validateStartingDevelopmentSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES));
		newHorizonsHeroes::validateStartingBookSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_BOOK_REPLACEMENTS));
		newHorizonsHeroes::validateRemainingStartSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_START_REPLACEMENTS));
		newHorizonsHeroes::validateCoroniusHolyWrathSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_CORONIUS_HOLY_WRATH));
		newHorizonsHeroes::validateFrailtySpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_FRAILTY_SPECIALTIES));
		newHorizonsHeroes::validateAenainFrailtySpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_AENAIN_FRAILTY_SPECIALTY));
		newHorizonsHeroes::validateReanimateSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_THANT_REANIMATE));
		newHorizonsHeroes::validateDefensiveStartSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_DEFENSIVE_START_SPECIALTIES));
		newHorizonsHeroes::validateOffensiveStartSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_OFFENSIVE_START_SPECIALTIES));
		newHorizonsHeroes::validateRemainingSpellSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_SPELL_SPECIALTIES));
		newHorizonsLighthouse::validateRulesSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_LIGHTHOUSE_DEPARTURE));
		newHorizonsNecromancy::validatePolicySerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_SKELETON_NECROMANCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_NECROMANCY_POLICY_V2));
		newHorizonsHeroes::validateWeightedPerkSerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES), h.hasFeature(Handler::Version::NEW_HORIZONS_R2_PERK_OFFERS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_STRICT_PERK_PROGRESSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
		newHorizonsHeroes::validateDruidSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES));
		validateSpecialtyOverrideSerialization(overrides, newHorizonsHeroes::SpecialtySerializationContext::fromHandler(h));
		newHorizonsHeroes::validateBottomlessMindSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_BOTTOMLESS_MIND));
		newHorizonsHeroes::validateMasterSpellwardSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_MASTER_SPELLWARD));
		newHorizonsHeroes::validateHasteSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_HASTE_SPECIALTIES));
	}

public:

private:
	// Decoded absence is significant. Read-only validation must not turn a
	// missing magic or command context into an explicit null override.
	template<typename Handler>
	void validateRead(const Handler & h, const JsonNode & overrides) const
	{
		const auto perkContext = perkSerializationContext(overrides);
		auto commandContext = overrides;
		commandContext["heroes"]["newHorizonsPerks"] = perkContext;
		newHorizonsHeroes::validateCommandOverrides(commandContext, h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION), h.hasFeature(Handler::Version::NEW_HORIZONS_ESTATES));
		validateCombatScalarOverrides(overrides,
			h.hasFeature(Handler::Version::NEW_HORIZONS_FINAL_LUCK),
			h.hasFeature(Handler::Version::NEW_HORIZONS_MORALE_EXTRA_DAMAGE));
		newHorizonsMagic::validateCanonicalSpellClausesSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
		newHorizonsHeroes::validateDefaultCreatureLineSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_DEFAULT_CREATURE_LINE_SUCCESSORS));
		newHorizonsHeroes::validateSylvanTacticsSerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_TACTICS));
		newHorizonsHeroes::validateRosterPolicyFormats(perkContext, overrides["heroes"]["newHorizons"], newHorizonsHeroes::RosterFormatSupport::of(h), false);
		newHorizonsHeroes::validateCrisisCommandProfileSerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_CRISIS_COMMAND));
		newHorizonsHeroes::validateNavigationStartSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS));
		newHorizonsProtectedMobility::validateRulesSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
		newHorizonsMagic::validateTravelDayEndSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_WATER_WALK_DAY_END),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FLY_DAY_END));
		newHorizonsHeroes::validateArtifactManaRegenerationSerialization(overrides["heroes"]["newHorizonsCapabilities"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_ARTIFACT_MANA_REGENERATION));
		newHorizonsHeroes::validateGlyphsOfFearSerialization(overrides["heroes"]["newHorizonsCapabilities"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_GLYPHS_OF_FEAR_AURA));
		newHorizonsHeroes::validateStartingDevelopmentSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES));
		newHorizonsHeroes::validateStartingBookSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_BOOK_REPLACEMENTS));
		newHorizonsHeroes::validateRemainingStartSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_START_REPLACEMENTS));
		newHorizonsHeroes::validateCoroniusHolyWrathSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_CORONIUS_HOLY_WRATH));
		newHorizonsHeroes::validateHasteSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_HASTE_SPECIALTIES));
		newHorizonsHeroes::validateReanimateSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_THANT_REANIMATE));
		newHorizonsHeroes::validateFrailtySpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_FRAILTY_SPECIALTIES));
		newHorizonsHeroes::validateAenainFrailtySpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_AENAIN_FRAILTY_SPECIALTY));
		newHorizonsHeroes::validateDefensiveStartSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_DEFENSIVE_START_SPECIALTIES));
		newHorizonsHeroes::validateOffensiveStartSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_OFFENSIVE_START_SPECIALTIES));
		newHorizonsHeroes::validateRemainingSpellSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_SPELL_SPECIALTIES));
		newHorizonsLighthouse::validateRulesSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_LIGHTHOUSE_DEPARTURE));
		newHorizonsNecromancy::validatePolicySerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_SKELETON_NECROMANCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_NECROMANCY_POLICY_V2));
		newHorizonsHeroes::validateWeightedPerkSerialization(perkContext,
			h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES), h.hasFeature(Handler::Version::NEW_HORIZONS_R2_PERK_OFFERS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_STRICT_PERK_PROGRESSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
		newHorizonsHeroes::validateDruidSpecialtySerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES));
		validateSpecialtyOverrideSerialization(overrides, newHorizonsHeroes::SpecialtySerializationContext::fromHandler(h));
		newHorizonsHeroes::validateBottomlessMindSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_BOTTOMLESS_MIND));
		newHorizonsHeroes::validateMasterSpellwardSerialization(overrides["heroes"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_MASTER_SPELLWARD));
		newHorizonsPlague::validateRuleSerialization(overrides["magic"]["newHorizons"],
			h.hasFeature(Handler::Version::NEW_HORIZONS_PLAGUEBEARER));
		newHorizonsNeutralArmies::validateOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_SIZE));
		newHorizonsNeutralArmies::calibration::validateOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION));
		newHorizonsRecruitmentGrowth::validateOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_GROWTH));
	}

public:
	template<typename Handler>
	void serialize(Handler & h)
	{
		if (h.saving)
		{
			JsonNode overrides = getAllOverrides();
			// Loading gives an uncaptured town specialization setting its empty entry
			// (loadSavedOverrides); write that entry as absent again, so a reloaded world
			// saves the bytes it was loaded from and every format writes the same absence.
			if(overrides.Struct().contains("towns") && overrides["towns"].Struct().contains(newHorizonsTowns::SPECIALIZATION_SETTING)
				&& overrides["towns"][newHorizonsTowns::SPECIALIZATION_SETTING].isStruct()
				&& overrides["towns"][newHorizonsTowns::SPECIALIZATION_SETTING].Struct().empty())
			{
				overrides["towns"].Struct().erase(newHorizonsTowns::SPECIALIZATION_SETTING);
				if(overrides["towns"].Struct().empty())
					overrides.Struct().erase("towns");
			}
			validateGovernorOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION) + h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS));
			newHorizonsTowns::validateSpecializationOverrides(overrides,
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS));
			newHorizonsTowns::validateTownConstructionOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS));
			validateGovernorResearchOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
			validateWrite(h, overrides);
			h & overrides;
		}
		else
		{
			JsonNode overrides;
			h & overrides;
			validateGovernorOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION) + h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS));
			newHorizonsTowns::validateSpecializationOverrides(overrides,
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS));
			newHorizonsTowns::validateTownConstructionOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS));
			validateGovernorResearchOverrides(overrides, h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
			validateRead(h, overrides);
			loadSavedOverrides(overrides);
		}
	}
};
