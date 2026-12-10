/*
 * CGameState.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "../network/InitializationProfile.h"
#include "../battle/NewHorizonsCommandResources.h"
#include "../battle/NewHorizonsWarfare.h"
#include "../battle/NewHorizonsElementalAttunement.h"
#include "../spells/NewHorizonsMagicArrow.h"
#include "../nativeRules/PreparedPilotRules.h"
#include "../nativeRules/CapturedRuleRef.h"

#include "../bonuses/BonusSerializationContext.h"

#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../pathfinder/NewHorizonsLighthouse.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../entities/hero/NewHorizonsCommandAdmission.h"
#include "../entities/hero/NewHorizonsMasteryRules.h"
#include "../entities/hero/NewHorizonsPerkRules.h"
#include "../entities/hero/NewHorizonsNecromancyPolicy.h"
#include "../entities/creature/NewHorizonsCreatureCategoryRules.h"
#include "../entities/artifact/RandomArtifactPool.h"

#include "../battle/HeroCommand.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/NewHorizonsTheChosen.h"
#include "../pathfinder/NewHorizonsProtectedMobility.h"
#include "../battle/NewHorizonsPlague.h"

#include "../bonuses/CBonusSystemNode.h"
#include "../callback/CNonConstInfoCallback.h"
#include "../callback/GameCallbackHolder.h"
#include "../caravan/Caravan.h"
#include "GovernorInterregnum.h"
#include "../entities/artifact/EArtifactClass.h"
#include "../LoadProgress.h"
#include "../LeadershipMode.h"

#include "GameStatistics.h"
#include "NewHorizonsAstrology.h"
#include "ReplayLog.h"
#include "BattleRootLifetime.h"
#include <optional>
#include "RumorState.h"
#include "mapObjects/CGObjectInstance.h"

#include <vcmi/Environment.h>

class EVictoryLossCheckResult;
class Services;
class IGameRandomizer;
class IMapService;
class CMap;
class CSaveFile;
class CLoadFile;
struct CPackForClient;
class CHeroClass;
struct EventCondition;
struct CampaignTravel;
class CStackInstance;
class CGameStateCampaign;
class TavernHeroesPool;
struct SThievesGuildInfo;
class CRandomGenerator;
class GameSettings;
class BattleInfo;
class UpgradeInfo;

namespace scripting
{
class MapEventDispatcher;
}

DLL_LINKAGE std::ostream & operator<<(std::ostream & os, const EVictoryLossCheckResult & victoryLossCheckResult);

class GameStateEnvironment final : public Environment
{
	CGameState & owner;
public:
	explicit GameStateEnvironment(CGameState & owner)
		:owner(owner)
	{}

	const Services * services() const final;
	const BattleCb * battle(const BattleID & battleID) const final;
	const GameCb * game() const final;
};

class DLL_LINKAGE CGameState : public CNonConstInfoCallback, public Serializeable
{
	// Engaged only on native destruction; released after ALL native members.
	std::optional<NativeBonusGraphAccess> nativeGraphRetirement; // Not serialized.
	friend class CGameStateCampaign;
	friend class BattleRootLifetime;
	friend class GameStatePackVisitor;
	BattleRootLifetime battleRootLifetime; // Not serialized; not graph/query exclusion.

	std::shared_ptr<StartInfo> initialOpts; //copy of settings received from pregame (not randomized)
	std::shared_ptr<StartInfo> scenarioOps;
	std::unique_ptr<CMap> map;

	std::unique_ptr<GameStateEnvironment> scriptingEnvironment;
	std::unique_ptr<scripting::Pool> scriptingPool;
	/// Runs the map's converted event script; null when the map has no event system. Server-only, rebuilt on load.
	std::unique_ptr<scripting::MapEventDispatcher> mapEventDispatcher;

public:
	bool leadershipBypass = false;
	/// Admitted match-wide Leadership rule, captured from the new-game request before
	/// map and hero initialization. Saves before format 1189 load as Soft.
	LeadershipMode leadershipMode = leadershipModes::DEFAULT;
	/// Captured match-wide Day's March rule (on by default). Off removes march left,
	/// its movement limit, warnings and AI planning. Saves before format 1191 load as on.
	bool daysMarchEnabled = true;

	/// List of currently ongoing battles
	std::vector<std::unique_ptr<BattleInfo>> currentBattles;
	/// ID that can be allocated to next battle
	BattleID nextBattleID = BattleID(0);

	//we have here all heroes available on this map that are not hired
	std::unique_ptr<TavernHeroesPool> heroesPool;

	/// list of players currently making turn. Usually - just one, except for simturns
	std::set<PlayerColor> actingPlayers;

	CGameState();
	virtual ~CGameState();
	CGameState & gameState() final { return *this; }
	const CGameState & gameState() const final { return *this; }
	void preInit(Services * services);

	void init(const IMapService * mapService, StartInfo * si, IGameRandomizer & gameRandomizer, Load::ProgressAccumulator &, bool allowSavingRandomMap = true);
	void updateOnLoad(const StartInfo & si);

	ui32 day; //total number of days in game
	/// Server-authored result for the next Astrology Week.  The result is
	/// replicated with NewTurn and persisted so a preview can never reroll at
	/// the week boundary or after save/load.
	AstrologyWeek nextAstrologyWeek;
	std::map<PlayerColor, PlayerState> players;
	std::map<uint32_t, caravans::Caravan> caravans;
	caravans::GovernorDispatchState caravanGovernorDispatches;
	newHorizonsGovernors::InterregnumState governorInterregnum;
	uint32_t nextCaravanId = 1;
	const caravans::Settings & getCaravanSettings() const { return caravanSettings; }
	void validateCaravanState() const;
	void suspendCaravansTo(ObjectInstanceID town);
	std::map<TeamID, TeamState> teams;
	CBonusSystemNode globalEffects;
	RumorState currentRumor;

	/// recording of this game, filled by the server and stored as part of every savegame
	ReplayLog replayLog;

	// NOTE: effectively AI mutex, only used by adventure map AI
	static std::shared_mutex mutex;

	void updateEntity(Metatype metatype, int32_t index, const JsonNode & data) override;

	bool giveHeroArtifact(CGHeroInstance * h, const ArtifactID & aid);
	/// picks next free hero type of the H3 hero init sequence -> chosen starting hero, then unused hero type randomly
	HeroTypeID pickNextHeroType(vstd::RNG & randomGenerator, const PlayerColor & owner);

	void apply(CPackForClient & pack);
	BattleField battleGetBattlefieldType(int3 tile, vstd::RNG & randomGenerator) const;

	PlayerRelations getPlayerRelations(PlayerColor color1, PlayerColor color2) const override;
	void calculatePaths(const std::shared_ptr<PathfinderConfig> & config) const override;
	std::vector<const CGObjectInstance*> guardingCreatures (int3 pos) const;

	/// Creates instance of spell scroll artifact with provided spell
	CArtifactInstance * createScroll(const SpellID & spellId);

	/// Creates instance of requested artifact
	/// For combined artifact this method will also create alll required components
	/// For scrolls this method will also initialize its spell
	CArtifactInstance * createArtifact(const ArtifactID & artId, const SpellID & spellId = SpellID::NONE);

	/// Returns battle in which selected player is engaged, or nullptr if none.
	/// Can NOT be used with neutral player, use battle by ID instead
	const BattleInfo * getBattle(const PlayerColor & player) const;
	/// Returns battle by its unique identifier, or nullptr if not found
	const BattleInfo * getBattle(const BattleID & battle) const;
	BattleInfo * getBattle(const BattleID & battle);

	// ----- victory, loss condition checks -----

	EVictoryLossCheckResult checkForVictoryAndLoss(const PlayerColor & player) const;
	bool checkForVictory(const PlayerColor & player, const EventCondition & condition) const; //checks if given player is winner
	PlayerColor checkForStandardWin() const; //returns color of player that accomplished standard victory conditions or 255 (NEUTRAL) if no winner
	bool checkForStandardLoss(const PlayerColor & player) const; //checks if given player lost the game

	void markObjectControlled(PlayerColor player, ObjectInstanceID id);
	bool hasEverControlled(PlayerColor player, ObjectInstanceID id) const;

	//fills tgi with info about other players that is available at given level of thieves' guild
	void obtainPlayersStats(SThievesGuildInfo & tgi, int level) const;
	const IGameSettings & getSettings() const override;
	const JsonNode & getHeroCommandRules() const override { return heroCommandRules; }
	const JsonNode & getMagicRules() const override { return magicRules; }
	std::shared_ptr<const nativeRules::CapturedRuleDocument> getCapturedMagicRules() const override { return magicRules.owner(); }
	const JsonNode & getHeroDevelopmentRules() const override { return heroDevelopmentRules; }
	const JsonNode & getHeroCapabilityRules() const override { return heroCapabilityRules; }
	const JsonNode & getHeroMasteryRules() const override { return heroMasteryRules; }
	const JsonNode & getHeroPerkRules() const override { return heroPerkRules; }
	nativeRules::CapturedRulePool * getCapturedRulePoolForAdmission() const override { return &capturedRulePool; }
	const nativeRules::CompiledCapabilityRules * getCompiledHeroCapabilityRules() const override
	{
		return heroCapabilityRules.owner() ? heroCapabilityRules.owner()->capabilities().get() : nullptr;
	}
	/// Replace the world default capture without reinterpreting existing heroes.
	void replaceCapturedPerkRules(JsonNode rules);
	/// Server load: upgrade Beta 12 equipment captures to the Quartermaster roster
	/// (newHorizonsQuartermaster::needsRosterMigration). All documents are validated
	/// before any hero changes; a failure leaves the game on its recorded rules.
	void migrateQuartermasterRoster();
	/// Same upgrade from explicit shipped perk and hero rules (tests supply them directly).
	void migrateQuartermasterRoster(const JsonNode & shippedPerks, const JsonNode & shippedHeroes);
	/// Load: original-table captures take the revised Quartermaster names and texts (needsPerkTableRefresh).
	void refreshQuartermasterPerkTable(const JsonNode & shippedPerks);
	const newHorizonsCreatures::CreatureCategoryRules & getCreatureCategoryRules() const override { return creatureCategoryRules; }
	const std::set<ArtifactID> & getRandomArtifactPoolExclusions() const override { return randomArtifactPoolExclusions; }

	StartInfo * getStartInfo()
	{
		return scenarioOps.get();
	}
	const StartInfo * getStartInfo() const final
	{
		return scenarioOps.get();
	}
	const StartInfo * getInitialStartInfo() const
	{
		return initialOpts.get();
	}
	void setSaveDirectory(const std::string & value);

	CMap & getMap()
	{
		return *map;
	}
	const CMap & getMap() const
	{
		return *map;
	}

	bool isVisibleFor(int3 pos, const PlayerColor player) const override;
	bool isVisibleFor(const CGObjectInstance * obj, const PlayerColor player) const override;
	template<class BoolPredicate>
	static bool iteratePositionsUntilTrue(const CGObjectInstance * obj, BoolPredicate && boolPredicate)
	{
		for(int fy = 0; fy < obj->getHeight(); ++fy)
		{
			for(int fx = 0; fx < obj->getWidth(); ++fx)
			{
				int3 pos = obj->anchorPos() + int3(-fx, -fy, 0);
				if(boolPredicate(pos))
					return true;
			}
		}
		return false;
	}

	Calendar getCalendar() const override;

	const scripting::Pool & getScriptContextPool() const final;
	const Environment & getScriptingEnvironment() const { return *scriptingEnvironment; }
	/// Null when the map has no event script - callers must check.
	scripting::MapEventDispatcher * getMapEventDispatcher() const { return mapEventDispatcher.get(); }

	void saveGame(CSaveFile & file) const;
	void loadGame(CLoadFile & file);

	/// Serializes the whole gamestate into a memory buffer. The replay log is deliberately left
	/// out - a snapshot lives inside that very log, and including it would nest snapshots.
	std::vector<std::byte> saveToMemory();
	/// Canonical replay writer returns bytes and their exact encoding together.
	ReplayPayload saveReplaySnapshot();

	/// Replaces contents of this gamestate with a snapshot made by saveToMemory().
	/// Identity of this object is preserved, so all shared_ptr's to it stay valid.
	void loadFromMemory(std::vector<std::byte> data);
	/// Historical replay bytes require proven per-payload provenance.
	void loadReplaySnapshot(ReplayPayload payload);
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
	void validateNewHorizonsNecromancyPolicySerialization(bool supportsV1, bool supportsV2) const;
	void validateNewHorizonsWeightedPerkSerialization(bool supported, bool r2Supported = false, bool strictSupported = false, bool optionalRerollSupported = false, bool passiveFactionSupported = false) const;
	void validateNativePilotSerialization(bool supported) const;
	void validateCommandSerialization(bool supported, bool leadershipSupported = false, bool fourOfferSupported = false, bool estatesSupported = false) const;
	void validateNewHorizonsDruidSpecialtySerialization(bool supported) const;
	void validateNewHorizonsSpecialtySerialization(const newHorizonsHeroes::SpecialtySerializationContext & context) const;
	void validateOwnedBonusSerialization(BonusSerializationContext context) const;

	void validateNewHorizonsIndividualSpecialtiesSerialization(bool supported, bool ridersSupported = false, bool schoolSupported = false, bool additionalSupported = false, bool recoverySupported = false) const;
	void validateNewHorizonsBottomlessMindSerialization(bool supported) const;
	void validateNewHorizonsMasterSpellwardSerialization(bool supported) const;
	void validateNewHorizonsArtifactManaRegenerationSerialization(bool supported) const;
	void validateNewHorizonsGlyphsOfFearSerialization(bool supported) const;
	void validateNewHorizonsStartingDevelopmentSerialization(bool supported) const;
	void validateNavigationStartSerialization(bool supported) const;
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
	/// Admits the new-game Leadership request into the world (host initialization only).
	void captureLeadershipMode();
	void validateGovernorsOptionSerialization(bool supported) const;
	void validateDaysMarchSerialization(bool supported) const;
	void validateCaravansOptionSerialization(bool supported) const;
	/// Admits the new-game Day's March request into the world (host initialization only).
	void captureDaysMarch();
	void validateRecruitmentGrowthSerialization(bool supported) const;
	void validateNewHorizonsCoroniusHolyWrathSerialization(bool supported) const;
	void validateSylvanTacticsSerialization(bool supported) const;
	void validateCrisisCommandSerialization(bool supported) const;
	void validateGovernorResearchSerialization(bool supported) const;
	void validateGovernorJurisdictionSerialization(bool supported) const;
	void validateGovernorExpansionSerialization(int formatLevel) const;
	void validateGovernorProjectTracksSerialization(bool supported) const;
	void validateGovernorFoundrySerialization(bool supported) const;
	void validateTownDevelopmentSerialization(bool supported, bool nameModeSupported = true) const;
	void validateFirstTavernHireSerialization(bool supported) const;

	template <typename Handler> void validateWorldWriteCompatibility(Handler & h) const;

	template <typename Handler> void serialize(Handler &h)
	{
		nhLoadProfile::Phase phase(h.saving ? "unclassified-world-write" : "unclassified-world-read");
		nhLoadProfile::Scope measured(h.saving ? nhLoadProfile::Metric::WorldWrite : nhLoadProfile::Metric::WorldRead);
		validateWorldWriteCompatibility(h);
		if(h.saving)
		{
			validateTownDevelopmentSerialization(
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS));
			validateGovernorFoundrySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES));
			validateGovernorExpansionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION) + h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS));
			validateGovernorProjectTracksSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS));
			validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
			validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
			validateFirstTavernHireSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_FIRST_TAVERN_HIRE));
		}
		h & scenarioOps;
		std::optional<nativeRules::CapturedRuleWireScope<Handler>> rulesScope;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_SHARED_CAPTURED_RULES))
		{
			if(h.saving) prepareCapturedRulePool();
			h & capturedRulePool;
			rulesScope.emplace(h, capturedRulePool);
		}
		h & initialOpts;
		h & actingPlayers;
		h & day;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_BYPASS))
			h & leadershipBypass;
		else if(!h.saving)
			leadershipBypass = false;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_MODES))
		{
			int32_t wire = leadershipModes::toWire(leadershipMode);
			h & wire;
			if(!h.saving)
				leadershipMode = leadershipModes::fromWire(wire);
		}
		else if(!h.saving)
			leadershipMode = leadershipModes::DEFAULT;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_DAYS_MARCH_OPTION))
			h & daysMarchEnabled;
		else if(!h.saving)
			daysMarchEnabled = true;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_ASTROLOGY_PREVIEW))
			h & nextAstrologyWeek;
		else if(h.saving && nextAstrologyWeek.known())
			throw std::runtime_error("Cannot write New Horizons Astrology preview to an older format");
		else if(!h.saving)
			nextAstrologyWeek = AstrologyWeek();
		h & map;
		if(!h.saving)
			validateNewHorizonsLegendaryReputationSerialization(true);
		h & players;
		h & teams;
		caravans::serializeState(h, caravanSettings, nextCaravanId, caravans, caravanGovernorDispatches);
		if(!h.saving)
			validateCaravanState();
		h & *heroesPool;
		h & globalEffects;
		h & currentRumor;
		h & campaign;

		if(h.hasFeature(Handler::Version::GAME_REPLAY_RECORDING))
		{
			// battles never survive a day boundary, but the counter must - a recorded
			// BattleStart carries the ID the server had handed out when it was recorded
			h & nextBattleID;
			h & replayLog;
		}

		if(h.hasFeature(Handler::Version::HERO_COMMANDS))
		{
			if(h.saving)
				heroCommands::validateRevisedRulesSerialization(heroCommandRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
			h & heroCommandRules;
			if(!h.saving)
			{
				heroCommands::validateRevisedRulesSerialization(heroCommandRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
				newHorizonsCommand::validateRulesSerialization(heroCommandRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
				newHorizonsWarfare::validateRulesSerialization(heroCommandRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY));
			newHorizonsElementalAttunement::validateSpellMetadataSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
			newHorizonsMagic::validateMagicArrowChargeSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
			heroCommands::validateRules(heroCommandRules);
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_TARGETED_COMMANDS)
					&& heroCommands::supportedByRules(heroCommandRules, HeroCommand::FOCUS_FIRE))
					throw std::runtime_error("Targeted world rules require the new save format");
			}
		}
		else if(!h.saving)
		{
			heroCommandRules = JsonNode();
		}

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_MAGIC))
		{
			if(h.saving)
				newHorizonsTheChosen::validateSerialization(magicRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
			h & magicRules;
			if(!h.saving)
				newHorizonsTheChosen::validateSerialization(magicRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_ORDERS));
			if(!h.saving)
				newHorizonsMagic::validateCanonicalSpellClausesSerialization(magicRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_IMPLOSION),
				h.hasFeature(Handler::Version::NEW_HORIZONS_SORCERY_REVISION));
			if(!h.saving)
			{
				newHorizonsMagic::validateTravelDayEndSerialization(magicRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_WATER_WALK_DAY_END),
				h.hasFeature(Handler::Version::NEW_HORIZONS_FLY_DAY_END));
				newHorizonsProtectedMobility::validateRulesSerialization(magicRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
				validateProtectedAdventureMobilitySerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS));
				newHorizonsPlague::validateRuleSerialization(magicRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_PLAGUEBEARER));
				newHorizonsMagic::validateRules(magicRules);
			}
		}
		else if(!h.saving)
			magicRules = JsonNode();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_HERO_GROWTH))
		{
			if(h.saving)
				h & heroDevelopmentRules;
			else
			{
				nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldDevelopment> candidate;
				h & candidate;
				nativeRules::validatePilotCreatures(candidate, h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
				heroDevelopmentRules = std::move(candidate);
			}
			if(!h.saving) newHorizonsHeroes::validateNavigationStartSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS));
			if(!h.saving) newHorizonsHeroes::validateDefaultCreatureLineSerialization(heroDevelopmentRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_DEFAULT_CREATURE_LINE_SUCCESSORS));
			if(!h.saving)
			{
				newHorizonsHeroes::validateStartingDevelopmentSerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES));
				newHorizonsHeroes::validateStartingBookSerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_STARTING_BOOK_REPLACEMENTS));
				newHorizonsHeroes::startingBookReplacement(heroDevelopmentRules, magicRules,
					HeroTypeID::NONE, SpellID::NONE);
			}
			if(!h.saving)
				newHorizonsHeroes::validateCoroniusHolyWrathSerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_CORONIUS_HOLY_WRATH));
			if(!h.saving)
			{
				newHorizonsHeroes::validateFrailtySpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_FRAILTY_SPECIALTIES));
				newHorizonsHeroes::validateAenainFrailtySpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_AENAIN_FRAILTY_SPECIALTY));
				newHorizonsHeroes::validateDefensiveStartSpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_DEFENSIVE_START_SPECIALTIES));
				newHorizonsHeroes::validateOffensiveStartSpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_OFFENSIVE_START_SPECIALTIES));
				newHorizonsHeroes::validateRemainingSpellSpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_SPELL_SPECIALTIES));
				newHorizonsLighthouse::validateRulesSerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_LIGHTHOUSE_DEPARTURE));
				newHorizonsHeroes::validateDruidSpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES));
				newHorizonsHeroes::validateCapturedSpecialtiesSerialization(heroDevelopmentRules,
				newHorizonsHeroes::SpecialtySerializationContext::fromHandler(h));
				newHorizonsHeroes::validateBottomlessMindSerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_BOTTOMLESS_MIND));
				newHorizonsHeroes::validateMasterSpellwardSerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_MASTER_SPELLWARD));
				newHorizonsHeroes::validateRemainingStartSerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_REMAINING_START_REPLACEMENTS));
				newHorizonsHeroes::validateReanimateSpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_THANT_REANIMATE));
				newHorizonsHeroes::validateHasteSpecialtySerialization(heroDevelopmentRules,
					h.hasFeature(Handler::Version::NEW_HORIZONS_HASTE_SPECIALTIES));
				newHorizonsHeroes::validateHeroRules(heroDevelopmentRules, false);
			}
		}
		else if(!h.saving)
			heroDevelopmentRules = JsonNode();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_CAPABILITIES))
		{
			if(h.saving)
				h & heroCapabilityRules;
			else
			{
				nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldCapability> candidate;
				h & candidate;
				newHorizonsHeroes::validateArmyCommandSerialization(candidate,
					h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY));
				newHorizonsHeroes::validateLeadershipEfficiencySerialization(candidate,
					h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY));
				newHorizonsHeroes::validateArtifactManaRegenerationSerialization(candidate,
					h.hasFeature(Handler::Version::NEW_HORIZONS_ARTIFACT_MANA_REGENERATION));
				newHorizonsHeroes::validateGlyphsOfFearSerialization(candidate,
					h.hasFeature(Handler::Version::NEW_HORIZONS_GLYPHS_OF_FEAR_AURA));
				newHorizonsHeroes::validateCapabilityRules(candidate, false);
				heroCapabilityRules = std::move(candidate);
			}
		}
		else if(!h.saving)
			heroCapabilityRules = JsonNode();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_MASTERIES))
		{
			h & heroMasteryRules;
			if(!h.saving)
				newHorizonsHeroes::validateMasteryRules(heroMasteryRules);
		}
		else if(!h.saving)
			heroMasteryRules = JsonNode();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_PERKS))
		{
			if(h.saving)
				h & heroPerkRules;
			else
			{
				nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::Perks> candidate;
				h & candidate;
				nativeRules::validatePilotPerks(candidate, h.hasFeature(Handler::Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
				newHorizonsHeroes::validateCommandPerkSerialization(candidate,
					h.hasFeature(Handler::Version::NEW_HORIZONS_COMMAND_AUTHORITY),
					h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY),
					h.hasFeature(Handler::Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION), h.hasFeature(Handler::Version::NEW_HORIZONS_ESTATES));
				heroPerkRules = std::move(candidate);
			}
			if(!h.saving) newHorizonsNecromancy::validatePolicySerialization(heroPerkRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_SKELETON_NECROMANCY),
				h.hasFeature(Handler::Version::NEW_HORIZONS_NECROMANCY_POLICY_V2));
			if(!h.saving) newHorizonsHeroes::validateWeightedPerkSerialization(heroPerkRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES), h.hasFeature(Handler::Version::NEW_HORIZONS_R2_PERK_OFFERS),
				h.hasFeature(Handler::Version::NEW_HORIZONS_STRICT_PERK_PROGRESSION),
				h.hasFeature(Handler::Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY),
				h.hasFeature(Handler::Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
			if(!h.saving) newHorizonsHeroes::validateSylvanTacticsSerialization(heroPerkRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_TACTICS));
			if(!h.saving) newHorizonsHeroes::validateCrisisCommandProfileSerialization(heroPerkRules,
				h.hasFeature(Handler::Version::NEW_HORIZONS_CRISIS_COMMAND));
			if(!h.saving)
				newHorizonsHeroes::validatePerkRules(heroPerkRules);
		}
		else
		{
			if(h.saving && newHorizonsHeroes::usesPerkRules(heroPerkRules))
				throw std::runtime_error("New Horizons perk world rules require the new save format");
			if(!h.saving)
				heroPerkRules = JsonNode();
		}

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_CREATURE_CATEGORIES))
		{
			if(h.saving)
				h & creatureCategoryRules;
			else
			{
				newHorizonsCreatures::CreatureCategoryRules candidate;
				h & candidate;
				newHorizonsCreatures::validateCreatureCategoryEntities(candidate);
				creatureCategoryRules = std::move(candidate);
			}
		}
		else if(!h.saving)
			creatureCategoryRules = newHorizonsCreatures::CreatureCategoryRules();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_RANDOM_ARTIFACT_POOL))
		{
			if(h.saving)
				artifactRandomPool::validateExclusions(randomArtifactPoolExclusions);
			h & randomArtifactPoolExclusions;
			if(!h.saving)
				artifactRandomPool::validateExclusions(randomArtifactPoolExclusions);
		}
		else if(h.saving && !randomArtifactPoolExclusions.empty())
			throw std::runtime_error("Random artifact pool exclusions require the new save format");
		else if(!h.saving)
			randomArtifactPoolExclusions.clear();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS))
			h & governorInterregnum;
		else if(!h.saving)
			governorInterregnum = {};

		if(!h.saving)
		{
			validateGovernorProjectTracksSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS));
			validateGovernorJurisdictionSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS));
			validateGovernorResearchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
		}
		if(!h.saving && h.loadingGamestate)
			restoreBonusSystemTree();
	}

private:
	caravans::Settings caravanSettings;
	void initCaravans();
	void validateCaravanSerialization(bool supported, bool governorSupported) const;
	// Mutable only at authoritative capture/load admission, never by rule queries.
	mutable nativeRules::CapturedRulePool capturedRulePool;
	void captureFreshWorldRules();
	void admitWorldRuleDocuments();
	void prepareCapturedRulePool();
	JsonNode heroCommandRules;
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldMagic> magicRules;
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldDevelopment> heroDevelopmentRules;
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldCapability> heroCapabilityRules;
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::Mastery> heroMasteryRules;
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::Perks> heroPerkRules;
	newHorizonsCreatures::CreatureCategoryRules creatureCategoryRules;
	std::set<ArtifactID> randomArtifactPoolExclusions;
	// ----- initialization -----
	void initNewGame(const IMapService * mapService, vstd::RNG & randomGenerator, bool allowSavingRandomMap, Load::ProgressAccumulator & progressTracking);
	void initGlobalBonuses();
	void initScriptVariables();
	void initGrailPosition(vstd::RNG & randomGenerator);
	void initRandomFactionsForPlayers(vstd::RNG & randomGenerator);
	void initOwnedObjects();
	void randomizeMapObjects(IGameRandomizer & gameRandomizer);
	void rebuildObjectControlHistory();
	void initPlayerStates();
	void placeStartingHeroes(vstd::RNG & randomGenerator);
	void placeStartingHero(const PlayerColor & playerColor, const HeroTypeID & heroTypeId, int3 townPos);
	void removeHeroPlaceholders();
	void initDifficulty();
	void adjustObjectsToMapBounds();
	void initHeroes(IGameRandomizer & gameRandomizer);
	void placeHeroesInTowns();
	void initFogOfWar();
	void initStartingBonus(IGameRandomizer & gameRandomizer);
	void initTowns(vstd::RNG & randomGenerator);
	void initTownNames(vstd::RNG & randomGenerator);
	void initMapObjects(IGameRandomizer & gameRandomizer);
	void initVisitingAndGarrisonedHeroes();
	void initCampaign();

	// ----- bonus system handling -----

	void buildBonusSystemTree();
	void buildGlobalTeamPlayerTree();
	void restoreBonusSystemTree();

	// ---- misc helpers -----

	CGHeroInstance * getUsedHero(const HeroTypeID & hid) const;
	bool isUsedHero(const HeroTypeID & hid) const; //looks in heroes and prisons
	std::set<HeroTypeID> getUnusedAllowedHeroes(bool alsoIncludeNotAllowed = false) const;
	HeroTypeID pickUnusedHeroTypeRandomly(vstd::RNG & randomGenerator, const PlayerColor & owner); // picks a unused hero type randomly
	bool isHeroAllowedForPlayer(const HeroTypeID & hid, const PlayerColor & owner);

	// ---- data -----
	Services * services;

	/// Pointer to campaign state manager. Nullptr for single scenarios
	std::unique_ptr<CGameStateCampaign> campaign;

	friend class IGameInfoCallback;
	friend class CMapHandler;
	friend class CGameHandler;
};

#include "CGameStateWriteCompatibility.h"
