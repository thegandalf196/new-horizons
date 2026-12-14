/*
 * PacksForLobby.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "../network/InitializationProfile.h"

#include "LobbyStartOptions.h"
#include "../bonuses/BonusSerializationContext.h"
#include "../entities/hero/NewHorizonsSpecialtySerialization.h"
#include "../pathfinder/NewHorizonsLighthouse.h"
#include "NetPacksBase.h"
#include "../modding/ModVerificationInfo.h"
#include "../serializer/ESerializationVersion.h"
#include "../texts/MetaString.h"

class CServerHandler;
class CVCMIServer;

class CampaignState;
class CMapInfo;
struct StartInfo;
class CMapGenOptions;
struct ClientPlayer;

struct DLL_LINKAGE CLobbyPackToPropagate : public CPackForLobby
{
};

struct DLL_LINKAGE CLobbyPackToServer : public CPackForLobby
{
	bool isForServer() const override;
};

struct DLL_LINKAGE LobbyClientConnected : public CLobbyPackToPropagate
{
	// Set by client before sending pack to server
	std::string uuid;
	std::vector<std::string> names;
	EStartMode mode = EStartMode::INVALID;
	// Changed by server before announcing pack
	GameConnectionID clientId = GameConnectionID::INVALID;
	GameConnectionID hostClientId = GameConnectionID::INVALID;
	ESerializationVersion version = ESerializationVersion::CURRENT;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & uuid;
		h & names;
		h & mode;

		h & clientId;
		h & hostClientId;
		h & version;
	}
};

struct DLL_LINKAGE LobbyClientDisconnected : public CLobbyPackToPropagate
{
	GameConnectionID clientId = GameConnectionID::INVALID;
	bool shutdownServer = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & clientId;
		h & shutdownServer;
	}
};

struct DLL_LINKAGE LobbyChatMessage : public CLobbyPackToPropagate
{
	std::string playerName;
	MetaString message;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & playerName;
		h & message;
	}
};

struct DLL_LINKAGE LobbyGuiAction : public CLobbyPackToPropagate
{
	enum EAction : ui8 {
		NONE, NO_TAB, OPEN_OPTIONS, OPEN_SCENARIO_LIST, OPEN_RANDOM_MAP_OPTIONS, OPEN_TURN_OPTIONS, OPEN_EXTRA_OPTIONS, BATTLE_MODE, OPEN_NEW_HORIZONS_OPTIONS
	} action = NONE;


	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & action;
	}
};

struct DLL_LINKAGE LobbyLoadProgress : public CLobbyPackToPropagate
{
	unsigned char progress;
	
	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & progress;
	}
};

struct DLL_LINKAGE LobbyRestartGame : public CLobbyPackToPropagate
{
	void visitTyped(ICPackVisitor & visitor) override;
	
	template <typename Handler> void serialize(Handler &h)
	{
	}
};

struct DLL_LINKAGE LobbyPrepareStartGame : public CLobbyPackToPropagate
{
	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
	}
};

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

	template <typename Handler> void serialize(Handler &h)
	{
		nhLoadProfile::Phase phase(h.saving ? "authority-lobby-write" : "client-lobby-read");
		nhLoadProfile::Scope measured(h.saving ? nhLoadProfile::Metric::LobbyWrite : nhLoadProfile::Metric::LobbyRead);
		if(h.saving)
			validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES));
		if(h.saving)
			validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
		if(h.saving)
			validateOwnedBonusSerialization(BonusSerializationContext::fromHandler(h));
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
};

struct DLL_LINKAGE LobbyQuickLoadGame : public CLobbyPackToPropagate
{
	std::string saveFilePath;  //"Saves/Quicksave"

	void visitTyped(ICPackVisitor & visitor) override;
	
	template <typename Handler> void serialize(Handler &h)
	{
			h & saveFilePath;
	}
};

struct DLL_LINKAGE LobbyChangeHost : public CLobbyPackToPropagate
{
	GameConnectionID newHostConnectionId = GameConnectionID::INVALID;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & newHostConnectionId;
	}
};

/// Sent by client to query current lobby state without joining as a player
struct DLL_LINKAGE LobbyQueryState : public CLobbyPackToServer
{
	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
	}
};

/// Server response to LobbyQueryState with compatibility info for preview
struct DLL_LINKAGE LobbyModsCheck : public CPackForLobby
{
	std::string vcmiVersion;
	ModCompatibilityInfo mods;
	std::string hostAccountDisplayName;
	std::vector<std::string> participantNames;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & vcmiVersion;
		h & mods;
		h & hostAccountDisplayName;
		h & participantNames;
	}
};

struct DLL_LINKAGE LobbyUpdateState : public CLobbyPackToPropagate
{
	LobbyState state;
	bool hostChanged = false; // Used on client-side only
	bool refreshList = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		lobbyStartOptions::serializeUpdate(h, state, refreshList);
	}
};

struct DLL_LINKAGE LobbySetMap : public CLobbyPackToServer
{
	std::shared_ptr<CMapInfo> mapInfo;
	std::shared_ptr<CMapGenOptions> mapGenOpts;

	LobbySetMap() : mapInfo(nullptr), mapGenOpts(nullptr) {}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & mapInfo;
		h & mapGenOpts;
	}
};

struct DLL_LINKAGE LobbySetCampaign : public CLobbyPackToServer
{
	std::shared_ptr<CampaignState> ourCampaign;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & ourCampaign;
	}
};

struct DLL_LINKAGE LobbySetCampaignMap : public CLobbyPackToServer
{
	CampaignScenarioID mapId = CampaignScenarioID::NONE;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & mapId;
	}
};

struct DLL_LINKAGE LobbySetCampaignBonus : public CLobbyPackToServer
{
	int bonusId = -1;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & bonusId;
	}
};

struct DLL_LINKAGE LobbySetBattleOnlyModeStartInfo : public CLobbyPackToPropagate
{
	std::shared_ptr<BattleOnlyModeStartInfo> startInfo;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & startInfo;
	}
};

struct DLL_LINKAGE LobbyChangePlayerOption : public CLobbyPackToServer
{
	enum EWhat : ui8 {UNKNOWN, TOWN, HERO, BONUS, TOWN_ID, HERO_ID, BONUS_ID};
	ui8 what = UNKNOWN;
	int32_t value = 0;
	PlayerColor color = PlayerColor::CANNOT_DETERMINE;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & what;
		h & value;
		h & color;
	}
};

struct DLL_LINKAGE LobbySetPlayer : public CLobbyPackToServer
{
	PlayerColor clickedColor = PlayerColor::CANNOT_DETERMINE;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & clickedColor;
	}
};

struct DLL_LINKAGE LobbySetPlayerName : public CLobbyPackToServer
{
	PlayerColor color = PlayerColor::CANNOT_DETERMINE;
	std::string name = "";

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & color;
		h & name;
	}
};

struct DLL_LINKAGE LobbySetPlayerHandicap : public CLobbyPackToServer
{
	PlayerColor color = PlayerColor::CANNOT_DETERMINE;
	Handicap handicap = Handicap();

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & color;
		h & handicap;
	}
};

struct DLL_LINKAGE LobbySetSimturns : public CLobbyPackToServer
{
	SimturnsInfo simturnsInfo;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & simturnsInfo;
	}
};

struct DLL_LINKAGE LobbySetTurnTime : public CLobbyPackToServer
{
	TurnTimerInfo turnTimerInfo;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & turnTimerInfo;
	}
};

struct DLL_LINKAGE LobbySetExtraOptions : public CLobbyPackToServer
{
	ExtraOptionsInfo extraOptionsInfo;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		lobbyStartOptions::serializeRequest(h, extraOptionsInfo);
	}
};

struct DLL_LINKAGE LobbySetDifficulty : public CLobbyPackToServer
{
	ui8 difficulty = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & difficulty;
	}
};

struct DLL_LINKAGE LobbyForceSetPlayer : public CLobbyPackToServer
{
	PlayerConnectionID targetConnectedPlayer = PlayerConnectionID::INVALID;
	PlayerColor targetPlayerColor = PlayerColor::CANNOT_DETERMINE;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & targetConnectedPlayer;
		h & targetPlayerColor;
	}
};

struct DLL_LINKAGE LobbyShowMessage : public CLobbyPackToPropagate
{
	MetaString message;
	
	void visitTyped(ICPackVisitor & visitor) override;
	
	template <typename Handler> void serialize(Handler & h)
	{
		h & message;
	}
};

struct DLL_LINKAGE LobbyPvPAction : public CLobbyPackToServer
{
	enum EAction : ui8 {
		NONE, COIN, RANDOM_TOWN, RANDOM_TOWN_VS
	};

	EAction action = NONE;
	std::vector<FactionID> bannedTowns;


	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & action;
		h & bannedTowns;
	}
};

struct DLL_LINKAGE LobbyDelete : public CLobbyPackToServer
{
	enum class EType : ui8 {
		SAVEGAME, SAVEGAME_FOLDER, RANDOMMAP
	};

	EType type = EType::SAVEGAME;
	std::string name;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler &h)
	{
		h & type;
		h & name;
	}
};
