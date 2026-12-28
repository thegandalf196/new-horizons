/*
 * StartInfo.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "vstd/DateUtils.h"

#include "GameConstants.h"
#include "DifficultyChoices.h"
#include "TurnTimerInfo.h"
#include "ExtraOptionsInfo.h"
#include "campaign/CampaignConstants.h"
#include "mapping/MapDifficulty.h"
#include "serializer/GameConnectionID.h"
#include "serializer/Serializeable.h"
#include "serializer/PlayerConnectionID.h"
#include "mapObjects/army/CStackBasicDescriptor.h"
#include "ResourceSet.h"

class CMap;
class CMapGenOptions;
class ITranslator;
class CampaignState;
class CMapInfo;
struct PlayerInfo;
class PlayerColor;

struct DLL_LINKAGE SimturnsInfo
{
	/// Minimal number of turns that must be played simultaneously even if contact has been detected
	int requiredTurns = 0;
	/// Maximum number of turns that might be played simultaneously unless contact is detected
	int optionalTurns = 0;
	/// If set to true, human and 1 AI can act at the same time
	bool allowHumanWithAI = false;
	/// If set to true, allied players can play simultaneously even after contacting each other
	bool ignoreAlliedContacts = true;

	bool operator == (const SimturnsInfo & other) const
	{
		return requiredTurns == other.requiredTurns &&
				optionalTurns == other.optionalTurns &&
				ignoreAlliedContacts == other.ignoreAlliedContacts &&
				allowHumanWithAI == other.allowHumanWithAI;
	}

	template <typename Handler>
	void serialize(Handler &h)
	{
		h & requiredTurns;
		h & optionalTurns;
		h & allowHumanWithAI;
		h & ignoreAlliedContacts;
	}
};

enum class PlayerStartingBonus : int8_t
{
	RANDOM   = -1,
	ARTIFACT =  0,
	GOLD     =  1,
	RESOURCE =  2
};

struct DLL_LINKAGE Handicap {
	TResources startBonus = TResources();
	int percentIncome = 100;
	int percentGrowth = 100;

	template <typename Handler>
	void serialize(Handler &h)
	{
		h & startBonus;
		h & percentIncome;
		h & percentGrowth;
	}
};

/// Struct which describes the name, the color, the starting bonus of a player
struct DLL_LINKAGE PlayerSettings
{
	PlayerStartingBonus bonus;
	FactionID castle;
	HeroTypeID hero;
	HeroTypeID heroPortrait; //-1 if default, else ID

	std::string heroNameTextId;
	PlayerColor color; //from 0 -

	Handicap handicap;

	std::string name;
	std::set<PlayerConnectionID> connectedPlayerIDs; //Empty - AI, or connectrd player ids
	bool compOnly; //true if this player is a computer only player; required for RMG
	template <typename Handler>
	void serialize(Handler &h)
	{
		h & castle;
		h & hero;
		h & heroPortrait;
		h & heroNameTextId;
		h & bonus;
		h & color;
		h & handicap;
		h & name;
		h & connectedPlayerIDs;
		h & compOnly;
	}

	PlayerSettings();
	bool isControlledByAI() const;
	bool isControlledByHuman() const;

	FactionID getCastleValidated() const;
	HeroTypeID getHeroValidated() const;
};

enum class EStartMode : int32_t
{
	NEW_GAME,
	LOAD_GAME,
	CAMPAIGN,
	INVALID = 255
};

/// Struct which describes the difficulty, the turn time,.. of a heroes match.
struct DLL_LINKAGE StartInfo : public Serializeable
{
	EStartMode mode;
	void validateNecromancyPolicySerialization() const;
	void validateDefaultCreatureLineSerialization() const;
	void validateCommandSerialization() const;
	/// The chess piece, 0 (pawn) to 4 (king): how the computer plays, and which map objects,
	/// events and quests exist. Read it as getComputerPlay() or getDifficulty().
	ui8 difficulty;
	/// What human players start with.
	EStartingResources startingResources = EStartingResources::AMPLE;
	/// What each computer player starts with.
	EStartingResources computerStartingResources = EStartingResources::MEAGRE;
	/// The match began before the piece said how well the computer plays, so it keeps the full play
	/// it began with. A new choice of the piece ends this.
	bool savedBeforeChoices = false;

	using TPlayerInfos = std::map<PlayerColor, PlayerSettings>;
	TPlayerInfos playerInfos; //color indexed

	time_t startTime;
	std::string saveDirectory;
	std::string fileURI;
	SimturnsInfo simturnsInfo;
	TurnTimerInfo turnTimerInfo;
	ExtraOptionsInfo extraOptionsInfo;
	std::string mapname; // empty for random map, otherwise name of the map or savegame
	bool createRandomMap() const { return mapGenOptions != nullptr; }
	std::shared_ptr<CMapGenOptions> mapGenOptions;

	std::shared_ptr<CampaignState> campState;

	/// Keep lobby-only options in both fresh-world copies, including the one used for Restart.
	std::unique_ptr<StartInfo> copyForInitialization() const;
	/// Apply admitted map settings before any creature stocks are generated.
	void applyMapStartOptions(CMap & map) const;

	PlayerSettings & getIthPlayersSettings(const PlayerColor & no);
	const PlayerSettings & getIthPlayersSettings(const PlayerColor & no) const;
	PlayerSettings * getPlayersSettings(PlayerConnectionID connectedPlayerId);

	// TODO: Must be client-side
	std::string getCampaignName(const ITranslator * translator) const;

	/// Why a save that carries these options belongs to another match than the one in progress, or nothing when it is of
	/// the same match. Both must be the current options (CGameState::getStartInfo), which is what a save carries. The
	/// initial ones are from before map generation removed the seats that a random map has no player for.
	std::optional<std::string> differenceFromMatch(const StartInfo & running) const;

	/// Controls check for handling of garrisons by AI in Restoration of Erathia campaigns to match H3 behavior
	bool restrictedGarrisonsForAI() const;

	EMapDifficulty getDifficulty() const;
	/// How well the computer is asked to play, as the AI reads it: the chess piece, or King in a match saved before the split.
	EComputerPlay getComputerPlay() const;
	/// What was chosen, with the piece itself.
	difficultyChoices::Choices getDifficultyChoices() const;
	/// One level for all three choices, as a campaign scenario has.
	void setDifficultyLevel(ui8 level);

	/// The request for this start. A campaign plays without Fog of War unless its screen asks for it.
	bool requestedFogOfWar() const
	{
		return mode == EStartMode::CAMPAIGN ? extraOptionsInfo.fogOfWar.value_or(false) : extraOptionsInfo.requestedFogOfWar();
	}

	template <typename Handler>
	void serialize(Handler &h)
	{
		if(h.saving)
			validateCommandSerialization();
		if(h.saving)
			validateNecromancyPolicySerialization();
		if(h.saving)
			validateDefaultCreatureLineSerialization();
		h & mode;
		h & difficulty;
		h & playerInfos;
		h & startTime;
		h & fileURI;
		h & simturnsInfo;
		h & turnTimerInfo;
		h & extraOptionsInfo;
		h & mapname;
		h & mapGenOptions;
		h & campState;
		if(!h.saving)
			validateCommandSerialization();
		if(!h.saving)
			validateNecromancyPolicySerialization();
		if(!h.saving)
			validateDefaultCreatureLineSerialization();
		if(h.hasFeature(Handler::Version::GAME_SESSION_DIRECTORY))
			h & saveDirectory;
		else if(!h.saving)
			saveDirectory.clear();
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_DIFFICULTY_CHOICES))
		{
			ui8 humanWire = static_cast<ui8>(startingResources);
			ui8 computerWire = static_cast<ui8>(computerStartingResources);
			h & humanWire;
			h & computerWire;
			h & savedBeforeChoices;
			if(!h.saving)
			{
				startingResources = difficultyChoices::startingResources(humanWire);
				computerStartingResources = difficultyChoices::startingResources(computerWire);
			}
		}
		else if(!h.saving)
		{
			setDifficultyLevel(difficulty);
			savedBeforeChoices = true;
		}
		else if(getComputerPlay() != EComputerPlay::KING)
			throw std::runtime_error("Cannot write the New Horizons computer's play to an older format");
		else if(getDifficultyChoices() != difficultyChoices::ofLevel(difficulty))
			throw std::runtime_error("Cannot write separate New Horizons starting resources to an older format");
	}

	StartInfo()
		: mode(EStartMode::INVALID)
		, difficulty(1)
		, startTime(std::time(nullptr))
	{

	}
};

struct ClientPlayer
{
	GameConnectionID connection;
	std::string name;

	template <typename Handler> void serialize(Handler &h)
	{
		h & connection;
		h & name;
	}
};

struct DLL_LINKAGE LobbyState
{
	std::shared_ptr<StartInfo> si;
	std::shared_ptr<CMapInfo> mi;
	std::map<PlayerConnectionID, ClientPlayer> playerNames; // id of player <-> player name;
	GameConnectionID hostClientId = GameConnectionID::INVALID;
	// TODO: Campaign-only and we don't really need either of them.
	// Before start both go into CCampaignState that is part of StartInfo
	CampaignScenarioID campaignMap;
	int campaignBonus;
	LobbyState() : si(new StartInfo()), campaignMap(CampaignScenarioID::NONE), campaignBonus(-1) {}

	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving && si)
			si->validateNecromancyPolicySerialization();
		if(h.saving && si)
			si->validateDefaultCreatureLineSerialization();
		if(h.saving && si)
			si->validateCommandSerialization();
		h & si;
		h & mi;
		h & playerNames;
		h & hostClientId;
		h & campaignMap;
		h & campaignBonus;
	}
};

struct DLL_LINKAGE LobbyInfo : public LobbyState
{
	std::string uuid;

	LobbyInfo() {}

	void verifyStateBeforeStart(bool ignoreNoHuman = false) const;

	bool isClientHost(GameConnectionID clientId) const;
	bool isPlayerHost(const PlayerColor & color) const;
	std::set<PlayerColor> getAllClientPlayers(GameConnectionID clientId) const;
	std::vector<PlayerConnectionID> getConnectedPlayerIdsForClient(GameConnectionID clientId) const;

	// Helpers for lobby state access
	std::set<PlayerColor> clientHumanColors(GameConnectionID clientId);
	PlayerColor clientFirstColor(GameConnectionID clientId) const;
	bool isClientColor(GameConnectionID clientId, const PlayerColor & color) const;
	PlayerConnectionID clientFirstId(GameConnectionID clientId) const; // Used by chat only!
	PlayerInfo & getPlayerInfo(PlayerColor color);
	TeamID getPlayerTeamId(const PlayerColor & color);
};

class DLL_LINKAGE BattleOnlyModeStartInfo : public Serializeable
{
public:
	TerrainId selectedTerrain;
	FactionID selectedTown;

	std::array<HeroTypeID, 2> selectedHero;
	std::array<std::array<CStackBasicDescriptor, GameConstants::ARMY_SIZE>, 2> selectedArmy;

	std::array<std::array<int, GameConstants::PRIMARY_SKILLS>, 2> primSkillLevel;
	std::array<std::array<std::pair<SecondarySkill, MasteryLevel::Type>, 8>, 2> secSkillLevel;

	std::array<std::map<ArtifactPosition, ArtifactID>, 2> artifacts;
	std::array<std::vector<SpellID>, 2> spells;

	std::array<bool, 2> warMachines;

	std::array<bool, 2> spellBook;

	BattleOnlyModeStartInfo();

	void serializeJson(JsonSerializeFormat & handler);

	template <typename Handler> void serialize(Handler &h)
	{
		h & selectedTerrain;
		h & selectedTown;
		h & selectedHero;
		h & selectedArmy;
		h & primSkillLevel;
		h & secSkillLevel;
		h & artifacts;
		h & warMachines;
		h & spellBook;
		h & spells;
	}
};
