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
#include "HeroSightings.h"
#include "RememberedObjects.h"
#include "SightWatch.h"
#include "../tournament/Tournament.h"
#include "../tournament/FightSnapshot.h"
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
	/// Captured match-wide Fog of War rule. Older saves load with it off, whatever new games start with.
	bool fogOfWarEnabled = false;
	/// Schedule and score of Tournament mode; absent in an ordinary match and in older saves.
	std::optional<tournament::Match> tournamentMatch;
	/// The two heroes on the morning of the scheduled fight in progress. Never saved.
	std::optional<tournament::FightSnapshot> tournamentFightSnapshot;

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

	/// Which tiles each team sees at this moment; derived, not saved.
	SightWatch sightWatch;
	/// What each team remembers of objects that changed out of its sight.
	RememberedObjects rememberedObjects;
	/// Where each team last saw the rival heroes that are out of its sight.
	HeroSightings heroSightings;

	/// recording of this game, filled by the server and stored as part of every savegame
	ReplayLog replayLog;

	// NOTE: effectively AI mutex, only used by adventure map AI
	static std::shared_mutex mutex;
	/// Moves whenever any game state is built, reloaded or has a pack applied (before and after):
	/// what was computed from a game state at one value may be stale at another.
	static uint64_t stateChanges();
	static void noteStateReplaced();

	void updateEntity(Metatype metatype, int32_t index, const JsonNode & data) override;

	bool giveHeroArtifact(CGHeroInstance * h, const ArtifactID & aid);
	/// picks next free hero type of the H3 hero init sequence -> chosen starting hero, then unused hero type randomly
	HeroTypeID pickNextHeroType(vstd::RNG & randomGenerator, const PlayerColor & owner);

	void apply(CPackForClient & pack);
	/// Sight and memory of the teams around the change of one pack. apply() calls both; whoever commits a pack
	/// in another way must call them as well.
	void beforeChange(CPackForClient & pack);
	void afterChange(CPackForClient & pack, bool bonusesChanged = false);
	BattleField battleGetBattlefieldType(int3 tile, vstd::RNG & randomGenerator) const;

	PlayerRelations getPlayerRelations(PlayerColor color1, PlayerColor color2) const override;
	void calculatePaths(const std::shared_ptr<PathfinderConfig> & config) const override;
	std::vector<const CGObjectInstance*> guardingCreatures (int3 pos) const;

	// Route searches of the simulation ask these for every tile. The game itself has nothing to remember, so it
	// answers from the map at once.
	using CNonConstInfoCallback::getTile;
	using CNonConstInfoCallback::getGuardingCreatures;
	const TerrainTile * getTile(int3 tile, bool verbose = true) const override;
	const TerrainTile * getTileUnchecked(int3 tile) const override;
	using CNonConstInfoCallback::getObjInstance;
	const CGObjectInstance * getObjInstance(ObjectInstanceID oid) const override;
	std::vector<const CGObjectInstance *> getGuardingCreatures(int3 tile) const override;
	bool isTileGuardedUnchecked(int3 tile) const override;
	bool checkForVisitableDir(const int3 & src, const int3 & dst) const override;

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
	/// Server load: captures from before Handling of Hazardous Beasts take the shipped Fortress and
	/// Shroud Skills (newHorizonsBeastsMigration). All documents are validated before any hero
	/// changes; a failure leaves the game on its recorded rules.
	void migrateHazardousBeasts();
	/// Same upgrade from explicit shipped perk and hero rules (tests supply them directly).
	void migrateHazardousBeasts(const JsonNode & shippedPerks, const JsonNode & shippedHeroes);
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
	void validateNewHorizonsNecromancyPolicySerialization() const;
	void validateNewHorizonsWeightedPerkSerialization(bool supported, bool r2Supported = false, bool strictSupported = false, bool optionalRerollSupported = false, bool passiveFactionSupported = false) const;
	void validateNativePilotSerialization() const;
	void validateCommandSerialization() const;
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
	void validateDefaultCreatureLineSerialization() const;
	void validateNewHorizonsStartingBookSerialization(bool supported) const;
	void validateNewHorizonsRemainingStartSerialization(bool supported) const;
	void validateNewHorizonsTravelDayEndSerialization(bool waterWalkSupported, bool flySupported) const;
	void validateCanonicalSpellClausesSerialization(bool supported, bool sorcerySupported = false) const;
	void validateCombatScalarSerialization(bool finalLuckSupported, bool moraleSupported) const;
	void validateNeutralLeadershipCalibrationSerialization(bool supported) const;
	/// Admits the new-game Leadership request into the world (host initialization only).
	void captureLeadershipMode();
	/// Admits the new-game Day's March request into the world (host initialization only).
	void captureDaysMarch();
	/// Admits the new-game Fog of War request into the world (host initialization only).
	void captureFogOfWar();
	/// Tournament mode (lib/tournament/TournamentSetup.cpp). Each does nothing in an ordinary match.
	void admitTournamentRequest();
	void openTournament();
	void keepOneHeroPerTournamentSide(vstd::RNG & randomGenerator);
	/// The end of a tournament for one side: the score, the loss of its hero or of its last town.
	std::optional<EVictoryLossCheckResult> checkTournamentOutcome(PlayerColor player) const;
	void validateNewHorizonsCoroniusHolyWrathSerialization(bool supported) const;
	void validateSylvanTacticsSerialization(bool supported) const;
	void validateGovernorResearchSerialization(bool supported) const;
	void validateGovernorJurisdictionSerialization(bool supported) const;
	void validateGovernorExpansionSerialization(int formatLevel) const;
	void validateGovernorProjectTracksSerialization(bool supported) const;
	void validateGovernorFoundrySerialization(bool supported) const;
	void validateTownDevelopmentSerialization(bool supported, bool nameModeSupported = true) const;
	void validateFirstTavernHireSerialization(bool supported) const;

	template <typename Handler> void validateWorldWriteCompatibility(Handler & h) const;

	template <typename Handler> void serialize(Handler &h);

private:
	template <typename Handler> void validateMatchOptionsWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateWorldRulesWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateWorldSpecialtiesWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateWorldHeroProgressionWriteCompatibility(Handler & h) const;
	template <typename Handler> void validateWorldTownWriteCompatibility(Handler & h) const;
	template <typename Handler> void serializeWorldOptions(Handler & h);
	template <typename Handler> void serializeWorldMapAndReplay(Handler & h);
	template <typename Handler> void serializeWorldCommandRules(Handler & h);
	template <typename Handler> void serializeWorldMagicRules(Handler & h);
	template <typename Handler> void serializeWorldDevelopmentRules(Handler & h);
	template <typename Handler> void serializeWorldCapabilitiesAndMasteries(Handler & h);
	template <typename Handler> void serializeWorldPerks(Handler & h);
	template <typename Handler> void serializeWorldCreatureAndArtifactRules(Handler & h);
	template <typename Handler> void serializeWorldGovernors(Handler & h);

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
#include "CGameStateSerialization.h"
