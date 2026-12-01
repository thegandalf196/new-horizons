/*
 * AIGateway.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "AIUtility.h"
#include "Goals/AbstractGoal.h"
#include "../../lib/CThreadHelper.h"
#include "../../lib/GameConstants.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/callback/CAdventureAI.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "Pathfinding/AIPathfinder.h"
#include "Engine/Nullkiller.h"
#include "Helpers/AdventureSpellExecution.h"
#include "Helpers/RouteActorObservation.h"
#include "Helpers/LevelUpOfferState.h"

#include <map>
#include <mutex>
#include <optional>
#include <set>

class AsyncRunner;

namespace NK2AI
{

class AIStatus
{
	AIGateway * aiGw;
	std::mutex mx;
	std::condition_variable cv;

	BattleState battle;
	std::map<QueryID, std::string> remainingQueries;
	std::map<int, QueryID> requestToQueryID; //IDs of answer-requests sent to server => query ids (so we can match answer confirmation from server to the query)
	std::vector<const CGObjectInstance *> objectsBeingVisited;
	bool ongoingHeroMovement;
	bool ongoingChannelProbing; // true if AI currently explore bidirectional teleport channel exits

	bool havingTurn;

	bool busy() const; // Caller holds mx.

public:
	AIStatus(AIGateway * aiGw);
	~AIStatus();
	void setBattle(BattleState BS);
	void setMove(bool ongoing);
	void setChannelProbing(bool ongoing);
	bool channelProbing();
	BattleState getBattle();
	void addQuery(QueryID ID, std::string description);
	void removeQuery(QueryID ID);
	int getQueriesCount();
	DLL_LINKAGE void startedTurn();
	void madeTurn();
	/// Waits until no battle, query, visit or movement is pending and every request sent so
	/// far is answered, so asynchronously produced queries are registered before acting.
	DLL_LINKAGE void waitTillFree();
	DLL_LINKAGE bool haveTurn();
	void attemptedAnsweringQuery(QueryID queryID, int answerRequestID);
	void receivedAnswerConfirmation(int answerRequestID, int result);
	void heroVisit(const CGObjectInstance * obj, bool started);
};

// The gateway is responsible for AI events handling. Copied from VCAI.h and refined a bit
// Probably we can use concept of hooks to handle event in their related goals
class DLL_LINKAGE AIGateway : public CAdventureAI
{
public:
	ObjectInstanceID destinationTeleport;
	int3 destinationTeleportPos;
	std::vector<ObjectInstanceID> teleportChannelProbingList; //list of teleport channel exits that not visible and need to be (re-)explored

	AIStatus status;
	AdventureSpellExecution adventureSpellExecution;
	RouteActorObservation routeActorObservation;
	std::string battlename;
	/// Same instance as in cbc. cbc is used to keep CAdventureAI simpler without unnecessary class requirements
	std::shared_ptr<CCallback> cc;
	std::unique_ptr<AsyncRunner> asyncTasks;

	ObjectInstanceID selectedObject;

	std::unique_ptr<Nullkiller> nullkiller;

	struct PendingMuster
	{
		ObjectInstanceID hero;
		ObjectInstanceID target;
		int week = -1;
	};
	mutable std::mutex musterMutex;
	mutable std::vector<PendingMuster> pendingMusters;
	bool warMachinePurchaseBudgetInitialized = false;
	si64 warMachinePurchaseBudgetRemaining = 0;
	std::map<ObjectInstanceID, std::set<ArtifactID>> requestedWarMachineArtifacts;
	std::map<ObjectInstanceID, std::set<ArtifactPosition>> reservedWarMachineSlots;
	std::set<ObjectInstanceID> reservedHoarderPurchaseHeroes;

	AIGateway();
	~AIGateway();

	//TODO: extract to appropriate goals
	void tryRealize(Goals::DigAtTile & g);
	void tryRealize(Goals::Trade & g);

	std::string getBattleAIName() const override;

	void initGameInterface(std::shared_ptr<Environment> env, std::shared_ptr<CCallback> callback) override;
	void yourTurn(QueryID queryID) override;

	void heroGotMastery(const newHorizonsHeroes::MasteryOffer & offer, QueryID queryID) override;
	void heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID queryID) override;
	void heroGotLevel(const CGHeroInstance * hero, PrimarySkill pskill, std::vector<SecondarySkill> & skills,
		const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID queryID) override; //one combined skill/perk choice
	void heroGotLevelWithReroll(const CGHeroInstance * hero, PrimarySkill pskill,
		std::vector<SecondarySkill> & skills, const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks,
		QueryID queryID, bool optionalRerollAvailable, QueryID replacesQueryID, int reachedLevel) override;
	void heroGotFourOfferLevel(const CGHeroInstance * hero, PrimarySkill pskill,
		const newHorizonsHeroes::FourOfferProgressionOffer & offers, QueryID queryID,
		bool optionalRerollAvailable, QueryID replacesQueryID, int reachedLevel) override;
	void commanderGotLevel(const CCommanderInstance * commander, std::vector<ui32> skills, QueryID queryID) override; //TODO
	void showBlockingDialog(const std::string & text, const std::vector<Component> & components, QueryID askID, const int soundID, bool selection, bool cancel, bool safeToAutoaccept) override; //Show a dialog, player must take decision. If selection then he has to choose between one of given components, if cancel he is allowed to not choose. After making choice, CCallback::selectionMade should be called with number of selected component (1 - n) or 0 for cancel (if allowed) and askID.
	void showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removableUnits, QueryID queryID, const MetaString & customTitle) override; //all stacks operations between these objects become allowed, interface has to call onEnd when done
	void showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID askID) override;
	void showMapObjectSelectDialog(QueryID askID, const Component & icon, const MetaString & title, const MetaString & description, const std::vector<ObjectInstanceID> & objects) override;
	void finish() override;

	void availableCreaturesChanged(const CGDwelling * town) override;
	void heroMoved(const TryMoveHero & details, bool verbose = true) override;
	void heroInGarrisonChange(const CGTownInstance * town) override;
	void centerView(int3 pos, int focusTime) override;
	void tileHidden(const FowTilesType & pos) override;
	void artifactMoved(const ArtifactLocation & src, const ArtifactLocation & dst) override;
	void artifactAssembled(const ArtifactLocation & al) override;
	void showTavernWindow(const CGObjectInstance * object, const CGHeroInstance * visitor, QueryID queryID) override;
	void showThievesGuildWindow(const CGObjectInstance * obj) override;
	void playerBlocked(int reason, bool start) override;
	void showPuzzleMap() override;
	void showShipyardDialog(const IShipyard * obj) override;
	void gameOver(PlayerColor player, const EVictoryLossCheckResult & victoryLossCheckResult) override;
	void artifactPut(const ArtifactLocation & al) override;
	void artifactRemoved(const ArtifactLocation & al) override;
	void artifactDisassembled(const ArtifactLocation & al) override;
	void heroVisit(const CGHeroInstance * visitor, const CGObjectInstance * visitedObj, bool start) override;
	void availableArtifactsChanged(const CGBlackMarket * bm = nullptr) override;
	void heroVisitsTown(const CGHeroInstance * hero, const CGTownInstance * town) override;
	void tileRevealed(const FowTilesType & pos) override;
	void heroExchangeStarted(ObjectInstanceID hero1, ObjectInstanceID hero2, QueryID query) override;
	void heroExperienceChanged(const CGHeroInstance * hero, si64 val) override;
	void heroPrimarySkillChanged(const CGHeroInstance * hero, PrimarySkill which, si64 val) override;
	void showRecruitmentDialog(const CGDwelling * dwelling, const CArmedInstance * dst, int level, QueryID queryID) override;
	void heroMovePointsChanged(const CGHeroInstance * hero) override;
	void garrisonsChanged(ObjectInstanceID id1, ObjectInstanceID id2) override;
	void newObject(const CGObjectInstance * obj) override;
	void showHillFortWindow(const CGObjectInstance * object, const CGHeroInstance * visitor) override;
	void playerBonusChanged(const Bonus & bonus, bool gain) override;
	void heroCreated(const CGHeroInstance *) override;
	void advmapSpellCast(const CGHeroInstance * caster, SpellID spellID) override;
	void showInfoDialog(EInfoWindowMode type, const std::string & text, const std::vector<Component> & components, int soundID) override;
	void requestRealized(PackageApplied * pa) override;
	void receivedResource() override;
	void objectRemoved(const CGObjectInstance * obj, const PlayerColor & initiator) override;
	void showUniversityWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID) override;
	void heroManaPointsChanged(const CGHeroInstance * hero) override;
	void heroSecondarySkillChanged(const CGHeroInstance * hero, int which, int val) override;
	void battleResultsApplied() override;
	void battleEnded() override;
	void beforeObjectPropertyChanged(const SetObjectProperty * sop) override;
	void objectPropertyChanged(const SetObjectProperty * sop) override;
	void buildChanged(const CGTownInstance * town, BuildingID buildingID, int what) override;
	void heroBonusChanged(const CGHeroInstance * hero, const Bonus & bonus, bool gain) override;
	void showMarketWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID) override;
	void showWorldViewEx(const std::vector<ObjectPosInfo> & objectPositions, bool showTerrain) override;
	std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState) override;

	void battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed) override;
	void battleEnd(const BattleID & battleID, const BattleResult * br, QueryID queryID) override;

	void invalidatePaths() override;
	std::string heroRoleDebugText(const CGHeroInstance * hero) const override;

	void makeTurn();

	void buildArmyIn(const CGTownInstance * t);
	void endTurn();

	// TODO: all the routines like recruiting hero or building army should be removed from here and extracted to elementar goals or whatever
	void recruitCreatures(const CGDwelling * d, const CArmedInstance * recruiter,
		ObjectInstanceID portalTownId = ObjectInstanceID::NONE);
	/// Return the useful owned external dwelling that this town may currently
	/// use through its Portal of Summoning. This is read-only; callers that
	/// execute a purchase must submit the weekly source choice first.
	const CGDwelling * getBestPortalRecruitmentDwelling(
		const CGTownInstance * town, const CCreatureSet * destination) const;
	/// Submit the town's one allowed Portal source replacement for this week.
	void selectPortalRecruitmentDwelling(const CGTownInstance * town, const CGDwelling * source);
	/// Buy from the real linked dwelling stock for a town army. The town remains
	/// the explicit Portal context in the authoritative request.
	void recruitPortalCreatures(const CGTownInstance * town, const CArmedInstance * recruiter);
	/// Try one rank-only New Horizons Muster request for an eligible town hero.  This
	/// only reads the town roster and sends the authoritative callback request;
	/// it never edits the replicated recruitment pool locally.
	void tryMusterCreatures(const CGHeroInstance * hero, const CGTownInstance * town);
	/// Try External Recruiter during its eligible external-dwelling visit query.
	void tryExternalMusterCreatures(const CGHeroInstance * hero, const CGDwelling * dwelling);
	bool hasPendingMuster(const CGHeroInstance * hero, const CGDwelling * dwelling) const;
	bool hasPendingMuster(const CGDwelling * dwelling) const;
	bool reserveMuster(const CGHeroInstance * hero, const CGDwelling * dwelling,
		int week, int usedThisWeek, int maximumUses);
	void releasePendingMuster(const CGHeroInstance * hero, const CGDwelling * dwelling, int week);
	void clearReplicatedMusters();
	void pickBestCreatures(const CArmedInstance * army, const CArmedInstance * source); //called when we can't find a slot for new stack

	void moveCreaturesToHero(const CGTownInstance * t);
	/// Prepare one usable reserve from owned town surplus, never an isolated army.
	void prepareDemonicReserve(const CGTownInstance * town);
	/// Submit a garrison swap only after the AI-side whole-army Leadership
	/// preflight. The server remains authoritative and validates the request.
	void swapGarrisonHero(const CGTownInstance * town);
	/// Buy useful, affordable machines from the current saved-rules shop offers
	/// for our heroes who visit or end their turn visiting one of our towns.
	void purchaseUsefulWarMachines(
		const CGTownInstance * onlyTown = nullptr,
		const CGHeroInstance * onlyHero = nullptr,
		std::optional<si64> availableGold = std::nullopt);
	void purchaseTownArtifacts(const CGTownInstance * town, HeroPtr heroPtr, ResourceSet & availableResources);
	void performObjectInteraction(const CGObjectInstance * obj, HeroPtr heroPtr);
	bool makePossibleUpgrades(const CArmedInstance * obj);
	/// Free intrinsic-benefit specialty conversion before ordinary turn planning.
	void upgradeGhosts();

	bool moveHeroToTile(int3 dst, const HeroPtr & heroPtr);
	void buildStructure(const CGTownInstance * t, BuildingID building);

	void lostHero(const HeroPtr & heroPtr) const; //should remove all references to hero (assigned tasks and so on)
	void waitTillFree();

	void validateObject(const CGObjectInstance * obj); //checks if object is still visible and if not, removes references to it
	void validateObject(ObjectIdRef obj); //checks if object is still visible and if not, removes references to it
	virtual std::vector<const CGObjectInstance *> getFlaggedObjects() const;

	void requestSent(const CPackForServer * pack, int requestID) override;
	void answerQuery(QueryID queryID, int selection) const;
	//special function that can be called ONLY from game events handling thread and will send request ASAP
	void executeActionAsync(const std::string & description, const std::function<void()> & whatToDo);

	static void cheatMapReveal(const std::unique_ptr<Nullkiller>& nullkiller);
	static void memorizeVisitableObj(const CGObjectInstance* obj, const std::unique_ptr<AIMemory>& memory, const std::unique_ptr<DangerHitMapAnalyzer>&
	                                 dangerHitMap, const PlayerColor& playerID, const std::shared_ptr<CCallback>& cc);
	static void memorizeVisitableObjs(const std::unique_ptr<AIMemory>& memory, const std::unique_ptr<DangerHitMapAnalyzer>& dangerHitMap, const PlayerColor&
	                                  playerID, const std::shared_ptr<CCallback>& cc);
	static void memorizeRevisitableObjs(const std::unique_ptr<AIMemory>& memory, const PlayerColor& playerID, const std::shared_ptr<CCallback>& cc);

	static void pickBestArtifacts(const std::shared_ptr<CCallback> & cc, const CGHeroInstance * h, const CGHeroInstance * other = nullptr);
private:
	LevelUpOfferState levelUpOffers;
	int chooseLevelUpAdvancement(const HeroPtr & hero, const std::vector<SecondarySkill> & skills,
		const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks);
	void heroGotLevelImpl(const CGHeroInstance * hero, PrimarySkill pskill,
		std::vector<SecondarySkill> & skills, const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks,
		QueryID queryID, bool registerQuery);

};

}
