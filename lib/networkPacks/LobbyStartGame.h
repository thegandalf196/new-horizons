/*
 * LobbyStartGame.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "NetPacksBase.h"
#include "../network/InitializationProfile.h"
#include "../bonuses/BonusSerializationContext.h"
#include "../entities/hero/NewHorizonsSpecialtySerialization.h"
#include <memory>

struct StartInfo;

struct DLL_LINKAGE LobbyStartGame : public CLobbyPackToPropagate
{
	// Set by server
	std::shared_ptr<StartInfo> initializedStartInfo;
	std::shared_ptr<CGameState> initializedGameState;

	void visitTyped(ICPackVisitor & visitor) override;
	void validateCrossSchoolFormulaSerialization(bool supported) const;
	void validateOpportunistSerialization(bool supported) const;
	void validateNewHorizonsProspectorSerialization(bool supported) const;
	void validateNewHorizonsScholarSerialization(bool supported) const;
	void validateProtectedAdventureMobilitySerialization(bool supported) const;
	void validateNewHorizonsRecruitersContactsSerialization(bool supported) const;
	void validatePlagueRulesSerialization(bool supported) const;
	void validateNewHorizonsLegendaryReputationSerialization(bool supported) const;
	void validateRecruitmentTrainingSerialization(bool supported, bool cohortsSupported = true) const;
	void validateExtendSpellSerialization(bool supported) const;
	void validateNewHorizonsSageSerialization(bool supported) const;
	void validateNewHorizonsMagnateSerialization(bool supported) const;
	void validateNewHorizonsHasteSpecialtySerialization(bool supported) const;
	void validateNewHorizonsThantReanimateSerialization(bool supported) const;
	void validateNewHorizonsFrailtySpecialtySerialization(bool supported) const;
	void validateNewHorizonsAenainFrailtySpecialtySerialization(bool supported) const;
	void validateNewHorizonsDefensiveStartSpecialtySerialization(bool supported) const;
	void validateNewHorizonsOffensiveStartSpecialtySerialization(bool supported) const;
	void validateNewHorizonsRemainingSpellSpecialtySerialization(bool supported) const;
	void validateNewHorizonsLighthouseSerialization(bool supported) const;
	void validateNewHorizonsWeightedPerkSerialization(bool supported, bool r2Supported = false, bool strictSupported = false, bool optionalRerollSupported = false, bool passiveFactionSupported = false) const;
	void validateNewHorizonsDruidSpecialtySerialization(bool supported) const;
	void validateNewHorizonsSpecialtySerialization(const newHorizonsHeroes::SpecialtySerializationContext & context, bool fourOfferSupported = false, bool estatesSupported = false) const;
	void validateNewHorizonsIndividualSpecialtiesSerialization(bool supported, bool ridersSupported = false, bool schoolSupported = false, bool additionalSupported = false, bool recoverySupported = false) const;
	void validateNewHorizonsBottomlessMindSerialization(bool supported) const;
	void validateNewHorizonsMasterSpellwardSerialization(bool supported) const;
	void validateNewHorizonsArtifactManaRegenerationSerialization(bool supported) const;
	void validateNewHorizonsGlyphsOfFearSerialization(bool supported) const;
	void validateNewHorizonsStartingDevelopmentSerialization(bool supported) const;
	void validateNavigationStartSerialization(bool supported) const;
	void validateNecromancyPolicySerialization(bool supportsV1, bool supportsV2) const;
	void validateDefaultCreatureLineSerialization(bool supported) const;
	void validateNewHorizonsStartingBookSerialization(bool supported) const;
	void validateNewHorizonsRemainingStartSerialization(bool supported) const;
	void validateNewHorizonsTravelDayEndSerialization(bool waterWalkSupported, bool flySupported) const;
	void validateCanonicalSpellClausesSerialization(bool supported, bool sorcerySupported = false) const;
	void validateCombatScalarSerialization(bool finalLuckSupported, bool moraleSupported) const;
	void validateNeutralArmySizeSerialization(bool supported) const;
	void validateNeutralLeadershipCalibrationSerialization(bool supported) const;
	void validateNeutralArmyStartOptionSerialization(bool supported) const;
	void validateLeadershipModeSerialization(bool supported) const;
	void validateGovernorsOptionSerialization(bool supported) const;
	void validateDaysMarchSerialization(bool supported) const;
	void validateCaravansOptionSerialization(bool supported) const;
	void validateRecruitmentGrowthSerialization(bool supported) const;
	void validateNewHorizonsCoroniusHolyWrathSerialization(bool supported) const;
	void validateCrisisCommandSerialization(bool supported) const;

	void validateOwnedBonusSerialization(BonusSerializationContext context) const;
	void validateGovernorResearchSerialization(bool supported) const;
	void validateGovernorJurisdictionSerialization(bool supported, bool tracksSupported = true, bool terrainProvisioningSupported = true) const;

	template <typename Handler> void serialize(Handler &h);

private:
	template <typename Handler> void validateGovernorAndBonusWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateMatchOptionsWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateGameplayRulesWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateSpecialtiesWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateHeroProgressionWriteCompatibility(Handler & h) const;
};

template <typename Handler>
inline void LobbyStartGame::serialize(Handler &h)
{
	nhLoadProfile::Phase phase(h.saving ? "authority-lobby-write" : "client-lobby-read");
	nhLoadProfile::Scope measured(h.saving ? nhLoadProfile::Metric::LobbyWrite : nhLoadProfile::Metric::LobbyRead);
	validateGovernorAndBonusWriteCompatibility(h);
	validateMatchOptionsWriteCompatibility(h);
	validateGameplayRulesWriteCompatibility(h);
	validateSpecialtiesWriteCompatibility(h);
	validateHeroProgressionWriteCompatibility(h);

	if (!h.saving)
		h.loadingGamestate = true;
	h & initializedStartInfo;
	h & initializedGameState;
	if(!h.saving)
		validateCanonicalSpellClausesSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
	if (!h.saving)
		h.loadingGamestate = false;
}

template <typename Handler>
void LobbyStartGame::validateGovernorAndBonusWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES));
	if(h.saving)
		validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
	if(h.saving)
		validateOwnedBonusSerialization(BonusSerializationContext::fromHandler(h));
}

template <typename Handler>
void LobbyStartGame::validateMatchOptionsWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNeutralArmyStartOptionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_START_OPTION));
	if(h.saving)
		validateLeadershipModeSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_MODES));
	if(h.saving)
		validateGovernorsOptionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS_OPTION));
	if(h.saving)
		validateDaysMarchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_DAYS_MARCH_OPTION));
	if(h.saving)
		validateCaravansOptionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS_OPTION));
	if(h.saving)
		validateNeutralArmySizeSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_SIZE));
	if(h.saving)
		validateNeutralLeadershipCalibrationSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION));
	if(h.saving)
		validateRecruitmentGrowthSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_GROWTH));
}

template <typename Handler>
void LobbyStartGame::validateGameplayRulesWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateCanonicalSpellClausesSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
	if(h.saving)
		validateCombatScalarSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_FINAL_LUCK),
			h.hasFeature(Handler::Version::NEW_HORIZONS_MORALE_EXTRA_DAMAGE));
	if(h.saving) validatePlagueRulesSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PLAGUEBEARER));
	if(h.saving)
		validateProtectedAdventureMobilitySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
	if(h.saving)
		validateRecruitmentTrainingSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_RECRUITMENT_TRAINING), h.hasFeature(Handler::Version::NEW_HORIZONS_DIPLOMACY_COHORTS));
	if(h.saving) validateCrisisCommandSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CRISIS_COMMAND));
}

template <typename Handler>
void LobbyStartGame::validateSpecialtiesWriteCompatibility(Handler & h) const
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
		validateNewHorizonsWeightedPerkSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES),
			h.hasFeature(Handler::Version::NEW_HORIZONS_R2_PERK_OFFERS),
			h.hasFeature(Handler::Version::NEW_HORIZONS_STRICT_PERK_PROGRESSION),
			h.hasFeature(Handler::Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
	if(h.saving)
		validateNewHorizonsDruidSpecialtySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES));
	if(h.saving)
		validateNewHorizonsSpecialtySerialization(
			newHorizonsHeroes::SpecialtySerializationContext::fromHandler(h),
			h.hasFeature(Handler::Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION), h.hasFeature(Handler::Version::NEW_HORIZONS_ESTATES));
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
void LobbyStartGame::validateHeroProgressionWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNewHorizonsStartingDevelopmentSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES));
	if(h.saving)
		validateNavigationStartSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS));
	if(h.saving)
		validateNecromancyPolicySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_SKELETON_NECROMANCY),
			h.hasFeature(Handler::Version::NEW_HORIZONS_NECROMANCY_POLICY_V2));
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
