/*
 * CGameHandler.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <vcmi/Environment.h>

#include "../lib/callback/IGameEventCallback.h"
#include "../lib/LoadProgress.h"
#include "../lib/mapObjects/GovernorProjectState.h"
#include "../lib/gameState/GameStatistics.h"
#include "../lib/networkPacks/PacksForServer.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/serializer/GameConnectionID.h"
#include "queries/HeroLevelUpOffer.h"
#include "TurnStartVisitScheduler.h"
#include "../lib/serializer/PlayerConnectionID.h"

struct SideInBattle;
class IMarket;
class SpellCastEnvironment;
class CCommanderInstance;
class EVictoryLossCheckResult;
class CRandomGenerator;
class GameRandomizer;
class StatisticDataSet;
class ServerCallback;

struct StartInfo;
struct TerrainTile;
struct CPackForServer;
struct HeroChoiceReply;
struct NewTurn;
struct CArtifactOperationPack;
struct CGarrisonOperationPack;
struct SetResources;
struct NewStructures;
struct SetStackEffect;
struct ChangeSpells;
struct CaravanCommand;

class HeroPoolProcessor;
class CVCMIServer;
class CBaseForGHApply;
class PlayerMessageProcessor;
class BattleProcessor;
class TurnOrderProcessor;
class TournamentProcessor;
class TurnTimerHandler;
class QueriesProcessor;
class CObjectVisitQuery;
class NewTurnProcessor;
class IGameServer;

namespace newHorizonsHeroes
{
struct PerkOfferCandidate;
}

namespace newHorizonsOutfits
{
struct Plan;
}

namespace scripting
{
class MapEventDispatcher;
}

class CGameHandler : public Environment, public IGameEventCallback
{
	IGameServer & server;

public:
	std::unique_ptr<HeroPoolProcessor> heroPool;
	std::unique_ptr<BattleProcessor> battles;
	std::unique_ptr<QueriesProcessor> queries;
	std::unique_ptr<TurnStartVisitScheduler> turnStartVisitScheduler;
	std::unique_ptr<TurnOrderProcessor> turnOrder;
	std::unique_ptr<TournamentProcessor> tournament;
	std::unique_ptr<TurnTimerHandler> turnTimerHandler;
	std::unique_ptr<NewTurnProcessor> newTurnProcessor;
	std::unique_ptr<GameRandomizer> randomizer;
	std::unique_ptr<StatisticDataSet> statistics;
	std::unique_ptr<SpellCastEnvironment> spellEnv;
	std::shared_ptr<CGameState> gs;

	//use enums as parameters, because doMove(sth, true, false, true) is not readable
	enum EGuardLook {CHECK_FOR_GUARDS, IGNORE_GUARDS};
	enum EVisitDest {VISIT_DEST, DONT_VISIT_DEST};
	enum ELEaveTile {LEAVING_TILE, REMAINING_ON_TILE};

	std::unique_ptr<PlayerMessageProcessor> playerMessages;

	//queries stuff
	QueryID QID;

	std::set<PlayerColor> uiReadyForDialogs;

	const Services * services() const override;
	const BattleCb * battle(const BattleID & battleID) const override;
	const GameCb * game() const override;
	IGameServer & gameServer() const;
	ServerCallback * spellcastEnvironment() const;

	bool isBlockedByQueries(const CPackForServer *pack, PlayerColor player);
	bool isAllowedExchange(ObjectInstanceID id1, ObjectInstanceID id2);
	void giveSpells(const CGTownInstance *t, const CGHeroInstance *h, bool includeAdventureSpells = false);

	IGameInfoCallback & gameInfo();
	const CGameState & gameState() const { return *gs; }

	// Helpers to create new object of specified type

	std::shared_ptr<CGObjectInstance> createNewObject(const int3 & visitablePosition, MapObjectID objectID, MapObjectSubID subID);
	void createWanderingMonster(const int3 & visitablePosition, CreatureID creature, int unitSize);
	void createBoat(const int3 & visitablePosition, BoatId type, PlayerColor initiator) override;
	void createHole(const int3 & visitablePosition, PlayerColor initiator);
	void newObject(std::shared_ptr<CGObjectInstance> object, PlayerColor initiator);

	explicit CGameHandler(IGameServer & server);
	CGameHandler(IGameServer & server, const std::shared_ptr<CGameState> & gamestate);
	~CGameHandler();

	//////////////////////////////////////////////////////////////////////////
	//from IGameInfoCallback
	//do sth
	void changeSpells(const CGHeroInstance * hero, bool give, const std::set<SpellID> &spells) override;
	void setResearchedSpells(const CGTownInstance * town, int level, const std::vector<SpellID> & spells, bool accepted) override;
	void buildStructureForced(ObjectInstanceID townID, BuildingID building) override;
	bool removeObject(const CGObjectInstance * obj, const PlayerColor & initiator) override;
	void addQuest(const PlayerColor & player, const QuestInfo & quest) override;
	void setQuestHintText(ObjectInstanceID obj, const MetaString & hint) override;
	void setOwner(const CGObjectInstance * obj, PlayerColor owner) override;
	void giveExperience(const CGHeroInstance * hero, TExpType val) override;
	void giveExperienceWithoutLevelUp(const CGHeroInstance * hero, TExpType val);
	void giveStackExperience(const CArmedInstance * army, TExpType val);
	void changePrimSkill(const CGHeroInstance * hero, PrimarySkill which, si64 val, ChangeValueMode mode) override;
	void changeSecSkill(const CGHeroInstance * hero, SecondarySkill which, int val, ChangeValueMode mode) override;

	void showBlockingDialog(const IObjectInterface * caller, BlockingDialog *iw) override;
	void showScriptDialog(BlockingDialog *iw) override;
	void showTeleportDialog(TeleportDialog *iw) override;
	void showGarrisonDialog(ObjectInstanceID upobj, ObjectInstanceID hid, bool removableUnits, const MetaString & customTitle) override;
	void showObjectWindow(const CGObjectInstance * object, EOpenWindowMode window, const CGHeroInstance * visitor, bool addQuery) override;

	/// Runs a converted map-event handler under a MapEventQuery so blocking script actions can pause and
	/// later resume it. `dispatch` invokes the specific dispatcher entry point and returns its coroutine
	/// handle (empty when the handler finished without pausing).
	void runScriptedEvent(scripting::MapEventDispatcher & dispatcher, PlayerColor player, ObjectInstanceID visitingHero,
		const std::function<std::optional<int>(scripting::MapEventDispatcher &)> & dispatch);
	void setScriptVariable(const std::string & scope, const std::string & name, const JsonNode & value) override;
	void giveResource(PlayerColor player, GameResID which, int val) override;
	void giveResources(PlayerColor player, const ResourceSet & resources) override;

	void giveCreatures(const CGHeroInstance * h, const CCreatureSet &creatures) override;
	void giveCreatures(const CArmedInstance *objid, const CGHeroInstance * h, const CCreatureSet &creatures, bool remove) override;
	void takeCreatures(ObjectInstanceID objid, const std::vector<CStackBasicDescriptor> &creatures, bool forceRemoval) override;
	bool changeStackType(const StackLocation &sl, const CCreature *c) override;
	bool changeStackCount(const StackLocation &sl, TQuantity count, ChangeValueMode mode) override;
	bool insertNewStack(const StackLocation &sl, const CCreature *c, TQuantity count) override;
	bool eraseStack(const StackLocation &sl, bool forceRemoval = false) override;
	bool swapStacks(const StackLocation &sl1, const StackLocation &sl2) override;
	bool addToSlot(const StackLocation &sl, const CCreature *c, TQuantity count) override;
	bool validateNeutralDiplomacyOffer(const CGCreature * source, const CGHeroInstance * hero, int64_t quotedGold) override;
	void tryJoiningArmy(const CArmedInstance *src, const CArmedInstance *dst, bool removeObjWhenFinished, bool allowMerging) override;
	bool moveStack(const StackLocation &src, const StackLocation &dst, TQuantity count = -1) override;

	void removeAfterVisit(const ObjectInstanceID & id) override;

	bool giveHeroNewArtifact(const CGHeroInstance * h, const CArtifact * artType, const SpellID & spellId, const ArtifactPosition & pos);
	bool giveHeroNewArtifact(const CGHeroInstance * h, const ArtifactID & artId, const ArtifactPosition & pos) override;
	bool giveHeroNewScroll(const CGHeroInstance * h, const SpellID & spellId, const ArtifactPosition & pos) override;
	bool putArtifact(const ArtifactLocation & al, const ArtifactInstanceID & id, std::optional<bool> askAssemble) override;
	void removeArtifact(const ArtifactLocation &al) override;
	void removeArtifact(const ObjectInstanceID & srcId, const std::vector<ArtifactPosition> & slotsPack);
	bool moveArtifact(const PlayerColor & player, const ArtifactLocation & src, const ArtifactLocation & dst) override;
	bool bulkMoveArtifacts(const PlayerColor & player, ObjectInstanceID srcId, ObjectInstanceID dstId, bool swap, bool equipped, bool backpack);
	bool manageBackpackArtifacts(const PlayerColor & player, const ObjectInstanceID & heroID, const ManageBackpackArtifacts::ManageCmd & sortType);
	bool saveArtifactsCostume(const PlayerColor & player, const ObjectInstanceID & heroID, uint32_t costumeIdx);
	/// The hero takes off the outfit worn now and puts on the other one.
	bool switchHeroOutfit(const PlayerColor & player, const ObjectInstanceID & heroID);
	/// Carries out a plan and tells the player what it could not do. `kind` is the text that names an outfit or a costume. False if nothing could be moved.
	bool dressHero(const PlayerColor & player, const CGHeroInstance & hero, const newHorizonsOutfits::Plan & plan,
		const char * kind, const std::string & number);
	bool switchArtifactsCostume(const PlayerColor & player, const ObjectInstanceID & heroID, uint32_t costumeIdx);
	bool eraseArtifactByClient(const ArtifactLocation & al);

	void heroVisitCastle(const CGTownInstance * obj, const CGHeroInstance * hero) override;
	void stopHeroVisitCastle(const CGTownInstance * obj, const CGHeroInstance * hero) override;
	void startBattle(const CArmedInstance *army1, const CArmedInstance *army2, int3 tile, const CGHeroInstance *hero1, const CGHeroInstance *hero2, const BattleLayout & layout, const CGTownInstance *town) override; //use hero=nullptr for no hero
	void startBattle(const CArmedInstance *army1, const CArmedInstance *army2) override; //if any of armies is hero, hero will be used, visitable tile of second obj is place of battle
	bool moveHero(ObjectInstanceID hid, int3 dst, EMovementMode movementMode, bool transit = false, PlayerColor asker = PlayerColor::NEUTRAL, const EPathfindingLayer & layer = EPathfindingLayer::AUTO) override;
	void giveHeroBonus(GiveBonus * bonus) override;
	void setMovePoints(SetMovePoints * smp) override;
	void setMovePoints(ObjectInstanceID hid, int val) override;
	void setManaPoints(ObjectInstanceID hid, int val) override;
	void restoreSpellPoints(ObjectInstanceID hid, int32_t amount) override;
	void spendSpellPoints(ObjectInstanceID hid, int64_t amount) override;
	void grantBufferSpellPoints(ObjectInstanceID hid, int32_t amount) override;
	void giveHero(ObjectInstanceID id, PlayerColor player, ObjectInstanceID boatId = ObjectInstanceID()) override;
	void changeObjPos(ObjectInstanceID objid, int3 newPos, const PlayerColor & initiator) override;
	void heroExchange(ObjectInstanceID hero1, ObjectInstanceID hero2) override;

	void changeFogOfWar(int3 center, ui32 radius, PlayerColor player, ETileVisibility mode) override;
	void changeFogOfWar(const FowTilesType &tiles, PlayerColor player,ETileVisibility mode) override;
	
	void castSpell(const spells::Caster * caster, SpellID spellID, const int3 &pos) override;
	void useChargeBasedSpell(const ObjectInstanceID & heroObjectID, const SpellID & spellID);
	std::function<void()> prepareChargeBasedSpellCompletion(const ObjectInstanceID & heroObjectID, const SpellID & spellID);

	/// Returns hero that is currently visiting this object, or nullptr if no visit is active
	const CGHeroInstance * getVisitingHero(const CGObjectInstance *obj);
	const CGObjectInstance * getVisitingObject(const CGHeroInstance *hero);
	bool isVisitCoveredByAnotherQuery(const CGObjectInstance *obj, const CGHeroInstance *hero) override;
	void setObjPropertyValue(ObjectInstanceID objid, ObjProperty prop, int32_t value) override;
	void setObjPropertyID(ObjectInstanceID objid, ObjProperty prop, ObjPropertyID identifier) override;
	void setRewardableObjectConfiguration(ObjectInstanceID objid, const Rewardable::Configuration & configuration) override;
	void setRewardableObjectConfiguration(ObjectInstanceID townInstanceID, BuildingID buildingID, const Rewardable::Configuration & configuration) override;
	void showInfoDialog(InfoWindow * iw) override;

	//////////////////////////////////////////////////////////////////////////
	void useScholarSkill(ObjectInstanceID hero1, ObjectInstanceID hero2);
	void setPortalDwelling(const CGTownInstance * town, bool forced = false, bool clear = false);
	void visitObjectOnTile(const TerrainTile &t, const CGHeroInstance * h);
	bool teleportHero(ObjectInstanceID hid, ObjectInstanceID dstid, ui8 source, PlayerColor asker = PlayerColor::NEUTRAL);
	void visitCastleObjects(const CGTownInstance * obj, const CGHeroInstance * hero) override;
	void visitCastleObjects(const CGTownInstance * obj, const std::vector<const CGHeroInstance * > & visitors);
	/// Whether a player decides for this hero; the simulation chooses for every other one.
	bool isAskedForHeroChoices(const CGHeroInstance * hero) const;
	/// From the start of the player's battle until its results and dialogs are done.
	bool isFighting(PlayerColor player) const;
	/// Opens the oldest thing the hero has to choose, unless a choice is open. Returns whether one is open.
	bool openNextHeroChoice(const CGHeroInstance * hero);
	/// A hero changed outside its level-ups: replaces the cards nobody can take any more.
	void refreshHeroChoice(const CGHeroInstance * hero);
	bool heroChoiceReply(const HeroChoiceReply & reply);
	void applyHeroChoice(const CGHeroInstance * hero, int32_t option);
	/// Applies answers held during a battle and continues whatever the player's heroes still owe.
	void resumeHeroProgression(PlayerColor player);
	/// The hero leaves its player with its choices; the new player gets them under new numbers.
	void releaseHeroChoices(const CGHeroInstance * hero);
	void adoptHeroChoices(const CGHeroInstance * hero);
	/// Takes over the level-up offer that formats before 1214 kept beside the heroes.
	void adoptSavedHeroProgression(const std::map<ObjectInstanceID, HeroLevelUp> & saved);
	void levelUpHero(const CGHeroInstance * hero, SecondarySkill skill);
	void levelUpHero(const CGHeroInstance * hero, const std::vector<newHorizonsHeroes::PerkOfferCandidate> & offer,
		size_t choice, uint64_t seed);
	void levelUpCommander (const CCommanderInstance * c, int skill); //secondary skill 1 to 6, special skill : skill - 100
	void levelUpCommander (const CCommanderInstance * c);

	void expGiven(const CGHeroInstance *hero); //triggers needed level-ups, handles also commander of this hero
	//////////////////////////////////////////////////////////////////////////

	void init(StartInfo *si, Load::ProgressAccumulator & progressTracking);
	void handleClientDisconnection(GameConnectionID connectionID, const std::vector<PlayerConnectionID> & disconnectedPlayerIds = {});
	void handleReceivedPack(GameConnectionID connectionId, CPackForServer & pack);
	bool hasPlayerAt(PlayerColor player, GameConnectionID connectionId) const;
	bool hasBothPlayersAtSameConnection(PlayerColor left, PlayerColor right) const;

	bool queryReply( QueryID qid, std::optional<int32_t> reply, PlayerColor player );
	bool buildBoat( ObjectInstanceID objid, PlayerColor player );
	bool setFormation( ObjectInstanceID hid, EArmyFormation formation );
	bool setTactics( ObjectInstanceID hid, bool enabled );
	bool setOpeningStance(ObjectInstanceID hid, HeroCommand stance);
	bool setTownName( ObjectInstanceID tid, std::string & name );
	bool tradeResources(const IMarket *market, ui32 amountToSell, PlayerColor player, GameResID toSell, GameResID toBuy);
	bool sacrificeCreatures(const IMarket * market, const CGHeroInstance * hero, const std::vector<SlotID> & slot, const std::vector<ui32> & count);
	bool sendResources(ui32 val, PlayerColor player, GameResID r1, PlayerColor r2);
	void informPlayerAboutSentResources(PlayerColor player, PlayerColor playerReceiver, const ResourceSet & resources);
	bool sellCreatures(ui32 count, const IMarket *market, const CGHeroInstance * hero, SlotID slot, GameResID resourceID);
	bool transformInUndead(const IMarket *market, const CGHeroInstance * hero, SlotID slot);
	bool transformInUndead(const IMarket * market, const CGHeroInstance * hero, const std::vector<SlotID> & slots);
	bool assembleArtifacts (ObjectInstanceID heroID, ArtifactPosition artifactSlot, bool assemble, ArtifactID assembleTo);
	bool buyArtifact( ObjectInstanceID hid, ArtifactID aid ); //for blacksmith and mage guild only -> buying for gold in common buildings
	bool buyArtifact( const IMarket *m, const CGHeroInstance *h, GameResID rid, ArtifactID aid); //for artifact merchant and black market -> buying for any resource in special building / advobject
	bool sellArtifact( const IMarket *m, const CGHeroInstance *h, ArtifactInstanceID aid, GameResID rid); //for artifact merchant selling
	//void lootArtifacts (TArtHolder source, TArtHolder dest, std::vector<ui32> &arts); //after battle - move al arts to winer
	bool buySecSkill( const IMarket *m, const CGHeroInstance *h, SecondarySkill skill);
	bool buyHouseOfWisdomScroll(const IMarket *m, const CGHeroInstance *h, SpellID spell);
	bool garrisonSwap(ObjectInstanceID tid);
	bool upgradeCreature( ObjectInstanceID objid, SlotID pos, CreatureID upgID );
	bool recruitToSlot(const StackLocation & slot, const CCreature * creature, TQuantity count) override;
	bool recruitCreatures(ObjectInstanceID objid, ObjectInstanceID dst, CreatureID crid, int32_t cram, int32_t level,
		PlayerColor player, ObjectInstanceID portalTownId = ObjectInstanceID::NONE);
	bool handleCaravanCommand(const CaravanCommand & command);
	void advanceCaravans(PlayerColor player);
	bool selectPortalDwelling(ObjectInstanceID townId, ObjectInstanceID sourceDwellingId, PlayerColor player);
	bool musterCreatures(ObjectInstanceID heroId, ObjectInstanceID targetId, CreatureID creatureId, PlayerColor player,
		CreatureID secondCreatureId = CreatureID::NONE, int32_t firstAmount = 0);
	bool arrangeDemonicReserve(ObjectInstanceID heroId, SlotID activeSlot, CreatureID creatureId,
		TQuantity amount, bool toReserve, PlayerColor player);
	bool buildStructure(ObjectInstanceID tid, BuildingID bid, bool force=false);//force - for events: no cost, no checkings
	bool assignTownSteward(ObjectInstanceID town, ObjectInstanceID hero, PlayerColor player);
	bool commissionGovernorResearch(ObjectInstanceID town, SpellID spell, PlayerColor player);
	bool commissionGovernorProject(ObjectInstanceID town, newHorizonsGovernors::ProjectType type,
		ObjectInstanceID target, SpellID spell, PlayerColor player, const std::vector<int3> & targetTiles = {}, newHorizonsGovernors::ProjectFocus focus = newHorizonsGovernors::ProjectFocus::NONE);
	void advanceGovernorResearch();
	void giveGovernorResearchSpells(const CGTownInstance * town, const CGHeroInstance * hero);
	bool visitTownBuilding(ObjectInstanceID tid, BuildingID bid);
	bool razeStructure(ObjectInstanceID tid, BuildingID bid);
	bool spellResearch(ObjectInstanceID tid, SpellID spellAtSlot, bool accepted);
	bool unlockNewHorizonsAdventureSpell(ObjectInstanceID townId, int32_t guildLevel);
	bool disbandCreature( ObjectInstanceID id, SlotID pos );
	bool arrangeStacks( ObjectInstanceID id1, ObjectInstanceID id2, ui8 what, SlotID p1, SlotID p2, si32 val, PlayerColor player);
	bool bulkMoveArmy(ObjectInstanceID srcArmy, ObjectInstanceID destArmy, SlotID srcSlot);
	bool bulkSplitStack(SlotID src, ObjectInstanceID srcOwner, si32 howMany);
	bool bulkMergeStacks(SlotID slotSrc, ObjectInstanceID srcOwner);
	bool bulkSplitAndRebalanceStack(SlotID slotSrc, ObjectInstanceID srcOwner);
	bool responseStatistic(PlayerColor player);
	bool save(const std::string &fname, PlayerColor playerToNotifyOnSuccess, int autosaveCountLimit = 0,
		PlayerColor playerToNotifyOnFailure = PlayerColor::CANNOT_DETERMINE);
	void load(const StartInfo &info);

	void onPlayerTurnStarted(PlayerColor which);
	void onPlayerTurnEnded(PlayerColor which);
	void onAdvInterfaceReady(PlayerColor player);
	void onNewTurn();
	void addStatistics(StatisticDataSet &stat) const;
	void sendQueryResolved(QueryID queryID);

	bool complain(const std::string &problem); //sends message to all clients, prints on the logs and return true
	void objectVisited( const CGObjectInstance * obj, const CGHeroInstance * h );
	void objectVisitEnded(const ObjectInstanceID & heroObjectID, PlayerColor player);
	bool dig(const CGHeroInstance *h);
	bool moveArmy(const CArmedInstance *src, const CArmedInstance *dst, bool allowMerging);

	std::map<ObjectInstanceID, uint8_t> pendingProdigyLevels;
	/// Heroes whose choice is being applied right now: nothing further opens for them yet.
	std::set<ObjectInstanceID> decidingHeroes;
	void validatePendingProdigyLevels() const;
	bool grantProdigyLevel(const CGHeroInstance * hero);
	void gainHeroLevel(const CGHeroInstance * hero);
	bool openRequiredPerk(const CGHeroInstance * hero, bool asked);
	bool openHeroMastery(const CGHeroInstance * hero);
	void withdrawHeroChoice(const CGHeroInstance * hero);
	bool rerollHeroChoice(const CGHeroInstance * hero, size_t skillIndex);

	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving)
		{
			validatePendingProdigyLevels();
		}
		if(h.saving && turnStartVisitScheduler->hasPending())
			throw std::runtime_error("Cannot discard pending town visits in an older save");
		h & QID;
		h & pendingProdigyLevels;
		std::map<ObjectInstanceID, HeroLevelUp> savedLevelUps;
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_PENDING_HERO_CHOICES))
			h & savedLevelUps;
		if(!h.saving)
		{
			validatePendingProdigyLevels();
			adoptSavedHeroProgression(savedLevelUps);
		}
		h & *randomizer;
		h & *battles;
		h & *heroPool;
		h & *playerMessages;
		h & *turnOrder;
		h & *turnTimerHandler;

		h & *statistics;
	}

	/// applies replay recording options of this game to the log kept inside the gamestate
	void configureReplayLog(bool gameIsNew);

	void sendAndApply(CPackForClient & pack) override;
	/// Prepare mirrored spells and the exact resource reward for an accepted teaching packet.
	void prepareSpellLearning(ChangeSpells & pack);
	void sendAndApply(CArtifactOperationPack & pack);
	void sendAndApply(CGarrisonOperationPack & pack);
	void sendAndApply(SetResources & pack);
	void sendAndApply(NewStructures & pack);

	void wrongPlayerMessage(GameConnectionID connectionID, const CPackForServer * pack, PlayerColor expectedplayer);
	/// Unconditionally throws with "Action not allowed" message
	[[noreturn]] void throwNotAllowedAction(GameConnectionID connectionID);
	/// Throws if player stated in pack is not making turn right now
	void throwIfPlayerNotActive(GameConnectionID connectionID, const CPackForServer * pack);
	/// Throws if object is not owned by pack sender
	void throwIfWrongOwner(GameConnectionID connectionID, const CPackForServer * pack, ObjectInstanceID id);
	/// Throws if player is not present on connection of this pack
	void throwIfWrongPlayer(GameConnectionID connectionID, const CPackForServer * pack, PlayerColor player);
	void throwIfWrongPlayer(GameConnectionID connectionID, const CPackForServer * pack);
	[[noreturn]] void throwAndComplain(GameConnectionID connectionID, const std::string & txt);

	bool isPlayerOwns(GameConnectionID connectionID, const CPackForServer * pack, ObjectInstanceID id);

	void start(bool resume);
	void tick(int millisecondsPassed);
	bool sacrificeArtifact(const IMarket * market, const CGHeroInstance * hero, const std::vector<ArtifactInstanceID> & arts);
	void spawnWanderingMonsters(CreatureID creatureID);

	// Check for victory and loss conditions
	void checkVictoryLossConditionsForPlayer(PlayerColor player);
	void checkVictoryLossConditions(const std::set<PlayerColor> & playerColors);
	void checkVictoryLossConditionsForAll();

	vstd::RNG & getRandomGenerator() override;

	friend class CVCMIServer;
private:
	class StackArrangement;
	bool redirectCaravan(const CaravanCommand & command);
	void notifyCannotMoveLastCreature(PlayerColor player);
	/// Lowers each hero that received marched troops in this operation (Day's March).
	void applyMarchLeftLimits(const CGarrisonOperationPack & pack);
	/// Least march left today among these slots (a whole day when none has marched).
	int lowestMarchLeft(const CArmedInstance & army, const std::vector<SlotID> & slots);
	/// Lowers a stack that absorbed other stacks (Skeleton Transformer) to their march left.
	void carryMarchLeft(const CArmedInstance & army, SlotID slot, int marchLeft);
	void initializeRecruitmentForBuilding(const CGTownInstance * town, BuildingID buildingID);
	void stampPhysicalAfflictionEffects(SetStackEffect & effects);

	struct LearningMentorAward
	{
		ObjectInstanceID mentorId;
		ObjectInstanceID recipientId;
		int32_t mentorLevelAtMeeting = 0;
		int32_t recipientLevelAtMeeting = 0;
		int32_t week = -1;
		TExpType experiencePerMentorLevel = 0;
		TExpType rawExperience = 0;
		TExpType experience = 0;
	};

	std::optional<LearningMentorAward> prepareLearningMentorAward(
		const CGHeroInstance * first, const CGHeroInstance * second);
	void grantLearningMentorAward(const std::optional<LearningMentorAward> & award);

	void getVictoryLossMessage(PlayerColor player, const EVictoryLossCheckResult & victoryLossCheckResult, InfoWindow & out) const;
	bool validateLeadershipStack(const CArmedInstance * destination, CreatureID creature, int64_t resultingCount,
		const char * operation = "unspecified");
	bool validateLeadershipArmyAddition(const CGHeroInstance * destination, const CCreatureSet & incoming);

	const std::string complainNoCreatures;
	const std::string complainNotEnoughCreatures;
	const std::string complainInvalidSlot;
};

class ExceptionNotAllowedAction : public std::exception
{

};
