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
	void validateCrossSchoolFormulaSerialization() const;
	void validateOpportunistSerialization() const;
	void validateNewHorizonsProspectorSerialization(bool supported) const;
	void validateNewHorizonsScholarSerialization() const;
	void validateProtectedAdventureMobilitySerialization() const;
	void validateNewHorizonsRecruitersContactsSerialization() const;
	void validatePlagueRulesSerialization(bool supported) const;
	void validateNewHorizonsLegendaryReputationSerialization() const;
	void validateRecruitmentTrainingSerialization() const;
	void validateExtendSpellSerialization() const;
	void validateNewHorizonsSageSerialization() const;
	void validateNewHorizonsMagnateSerialization() const;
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
	void validateNewHorizonsSpecialtySerialization(const newHorizonsHeroes::SpecialtySerializationContext & context) const;
	void validateNewHorizonsIndividualSpecialtiesSerialization(bool supported, bool ridersSupported = false, bool schoolSupported = false, bool additionalSupported = false, bool recoverySupported = false) const;
	void validateNewHorizonsBottomlessMindSerialization(bool supported) const;
	void validateNewHorizonsMasterSpellwardSerialization(bool supported) const;
	void validateNewHorizonsArtifactManaRegenerationSerialization(bool supported) const;
	void validateNewHorizonsGlyphsOfFearSerialization(bool supported) const;
	void validateNewHorizonsStartingDevelopmentSerialization(bool supported) const;
	void validateNavigationStartSerialization(bool supported) const;
	void validateNecromancyPolicySerialization() const;
	void validateDefaultCreatureLineSerialization() const;
	void validateNewHorizonsStartingBookSerialization(bool supported) const;
	void validateNewHorizonsRemainingStartSerialization(bool supported) const;
	void validateNewHorizonsTravelDayEndSerialization(bool waterWalkSupported, bool flySupported) const;
	void validateCanonicalSpellClausesSerialization(bool supported, bool sorcerySupported = false) const;
	void validateCombatScalarSerialization(bool finalLuckSupported, bool moraleSupported) const;
	void validateNeutralLeadershipCalibrationSerialization(bool supported) const;
	void validateNewHorizonsCoroniusHolyWrathSerialization(bool supported) const;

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
		validateCanonicalSpellClausesSerialization(true,
			true);
	if (!h.saving)
		h.loadingGamestate = false;
}

template <typename Handler>
void LobbyStartGame::validateGovernorAndBonusWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateGovernorJurisdictionSerialization(true,
			true,
			true);
	if(h.saving)
		validateGovernorResearchSerialization(true);
	if(h.saving)
		validateOwnedBonusSerialization(BonusSerializationContext::fromHandler(h));
}

template <typename Handler>
void LobbyStartGame::validateMatchOptionsWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNeutralLeadershipCalibrationSerialization(true);
}

template <typename Handler>
void LobbyStartGame::validateGameplayRulesWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateCanonicalSpellClausesSerialization(true,
			true);
	if(h.saving)
		validateCombatScalarSerialization(true,
			true);
	if(h.saving) validatePlagueRulesSerialization(true);
	if(h.saving)
		validateProtectedAdventureMobilitySerialization();
	if(h.saving)
		validateRecruitmentTrainingSerialization();
}

template <typename Handler>
void LobbyStartGame::validateSpecialtiesWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNewHorizonsFrailtySpecialtySerialization(true);
	if(h.saving)
		validateNewHorizonsAenainFrailtySpecialtySerialization(true);
	if(h.saving)
		validateNewHorizonsDefensiveStartSpecialtySerialization(true);
	if(h.saving)
		validateNewHorizonsOffensiveStartSpecialtySerialization(true);
	if(h.saving)
		validateNewHorizonsRemainingSpellSpecialtySerialization(true);
	if(h.saving)
		validateNewHorizonsLighthouseSerialization(true);
	if(h.saving)
		validateNewHorizonsWeightedPerkSerialization(true,
			true,
			true,
			true,
			true);
	if(h.saving)
		validateNewHorizonsDruidSpecialtySerialization(true);
	if(h.saving)
		validateNewHorizonsSpecialtySerialization(
			newHorizonsHeroes::SpecialtySerializationContext::fromHandler(h));
	if(h.saving)
		validateNewHorizonsBottomlessMindSerialization(true);
	if(h.saving)
		validateNewHorizonsMasterSpellwardSerialization(true);
	if(h.saving)
		validateNewHorizonsRemainingStartSerialization(true);
	if(h.saving)
		validateOpportunistSerialization();
	if(h.saving)
		validateCrossSchoolFormulaSerialization();
	if(h.saving)
		validateNewHorizonsArtifactManaRegenerationSerialization(true);
	if(h.saving)
		validateNewHorizonsGlyphsOfFearSerialization(true);
}

template <typename Handler>
void LobbyStartGame::validateHeroProgressionWriteCompatibility(Handler & h) const
{
	if(h.saving)
		validateNewHorizonsStartingDevelopmentSerialization(true);
	if(h.saving)
		validateNavigationStartSerialization(true);
	if(h.saving)
		validateNecromancyPolicySerialization();
	if(h.saving)
		validateDefaultCreatureLineSerialization();
	if(h.saving)
		validateNewHorizonsStartingBookSerialization(true);
	if(h.saving)
		validateNewHorizonsTravelDayEndSerialization(true,
			true);
	if(h.saving)
		validateNewHorizonsCoroniusHolyWrathSerialization(true);
	if(h.saving)
		validateNewHorizonsThantReanimateSerialization(true);
	if(h.saving)
		validateNewHorizonsHasteSpecialtySerialization(true);
	if(h.saving)
		validateNewHorizonsMagnateSerialization();
	if(h.saving)
		validateNewHorizonsProspectorSerialization(true);
	if(h.saving)
		validateNewHorizonsScholarSerialization();
	if(h.saving)
		validateNewHorizonsRecruitersContactsSerialization();
	if(h.saving)
		validateNewHorizonsLegendaryReputationSerialization();
	if(h.saving)
		validateExtendSpellSerialization();
	if(h.saving)
		validateNewHorizonsSageSerialization();
}
