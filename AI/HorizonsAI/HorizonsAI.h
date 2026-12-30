/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/callback/CAdventureAI.h"
#include "AdventurePlanner.h"
#include "BattleRecord.h"
#include "Strategy.h"
#include "TownPlan.h"

class HorizonsAI final : public CAdventureAI
{
	std::shared_ptr<CCallback> cb;
	bool playing = false, inMovement = false, inCombat = false, skipGovernors = false;
	bool submitting = false, ending = false;
	int actions = 0;
	/// A query answer in flight. A rejected one is sent again with `fallback`.
	struct Answer
	{
		enum class Kind { SELECTION, HERO_CHOICE };
		QueryID query;
		int choice = 0, fallback = 0;
		Kind kind = Kind::SELECTION;
		ObjectInstanceID hero = ObjectInstanceID::NONE;
		int sends = 0;
	};
	static constexpr int maximumActions = 256, maximumLandings = 32, maximumAnswerSends = 3, maximumRejectedEndTurns = 3, maximumRejectedCommands = 3;
	int rejectedCommands = 0, rejectedEndTurns = 0, landings = 0;
	std::set<int> pending;
	std::map<int, Answer> answers;
	std::optional<Answer> unresolved;
	std::optional<int> governanceReceipt, endTurnReceipt, fieldReceipt, sent;
	std::set<std::pair<ObjectInstanceID,int>> townAttempts;
	std::map<ObjectInstanceID,horizons::HeroCampaign> campaigns;
	std::set<ObjectInstanceID> resting;
	/// Heroes already sent to hand their army over today, and whether the hero now walking is one.
	std::set<ObjectInstanceID> pooled;
	bool pooling = false;
	/// The player's goals. Worked out again when a battle, a capture or a hand-over changed what they rest on.
	horizons::Strategy strategy;
	bool strategyStale = true;
	/// The last command was one for the towns, and nothing it did was reported to change where heroes can walk.
	bool samePaths = false;
	double reviewedTroops = 0; ///< the strongest army when the goals were last worked out
	/// Every hero rests while a goal lacks power: the gold kept for halls buys troops today.
	bool powerFirst = false;
	bool exitsDue = false; ///< The report on where endangered heroes could go is still to be written this turn.
	horizons::TownLedger ledger;
	std::vector<int64_t> settledTowns; ///< the outlook with which the towns last found nothing to do
	horizons::BattleRecord record;
	std::set<BattleID> fled; ///< battles in progress a retreat was already asked for in
	/// Where each hero stood and how far it could walk when the turn began.
	std::map<ObjectInstanceID,std::pair<int3,int>> dawn;
	ObjectInstanceID movingHero = ObjectInstanceID::NONE;
	std::optional<horizons::Advance> route;
	int3 origin;
	void advance();
	HeroChoiceAsker choices;
	/// Decides what the player's heroes have pending. Returns whether an answer is under way.
	bool decideHeroChoices();
	bool isOpenChoice(const Answer & answer) const;
	void choose(ObjectInstanceID hero, QueryID id, int option, int fallback = 0);
	void reply(QueryID id, int answer, int fallback = 0);
	bool submit(Answer answer);
	void settleAnswer(Answer answer, bool accepted);
	void answerUnresolved();
	void settleEndTurn(bool accepted);
	void settleCommand(int request, int packType, bool accepted);
	bool commandHero();
	void reviewStrategy();
	/// Replaces the donor's route when its troops are worth more to the player's goal.
	bool gatherForGoal(const CGHeroInstance & donor);
	bool poolArmies();
	bool handOver(const CGHeroInstance & donor, const CGHeroInstance & carrier);
	/// Joiners that ask for Gold and have no room are fought, as the hero planned. The offer would stay open for ever.
	bool refusesJoiners(const std::vector<Component> & components) const;
	bool idle(const CGHeroInstance & hero) const;
	bool everyoneIdle() const;
	void reportIdleHeroes();
	horizons::Spending spending() const;
	/// What the towns' decisions rest on: treasury, garrisons and the heroes standing in them.
	std::vector<int64_t> townOutlook() const;
	bool developTowns();
	/// The same, noting that a command for the towns leaves the heroes' routes as they are.
	bool developTownsOnly();
	/// Has a hero put on what it carries about, and what a hero in the same town can spare it.
	bool shareArtifacts();
	void dispatch(const CGHeroInstance & hero);
	bool landTraveler();
	/// Orders a boat where a hero stands in the yard that is worth one, or in an own town with a shipyard.
	bool launchBoat();
	void reconcileMove();
public:
	void initGameInterface(std::shared_ptr<Environment>, std::shared_ptr<CCallback>) override;
	std::string getBattleAIName() const override;
	void yourTurn(QueryID) override;
	void heroChoicePending(const CGHeroInstance * hero) override;
	void heroMoved(const TryMoveHero &, bool) override;
	void invalidatePaths() override { samePaths = false; }
	void requestSent(const CPackForServer *, int id) override;
	void requestRealized(PackageApplied *) override;
	void playerBlocked(int reason, bool start) override;
	void battleEnded() override;
	void activeStack(const BattleID &, const CStack *) override;
	AutocombatPreferences battlePreferences() const override;
	void battleStart(const BattleID &, const CCreatureSet *, const CCreatureSet *, int3, const CGHeroInstance *,
		const CGHeroInstance *, BattleSide, bool) override;
	void battleEnd(const BattleID &, const BattleResult *, QueryID) override;
	void playerEndsTurn(PlayerColor p) override;
	void finish() override;
	void heroGotLevel(const CGHeroInstance *, PrimarySkill, std::vector<SecondarySkill> &,
		const std::vector<newHorizonsHeroes::PerkOfferCandidate> &, QueryID) override;
	void heroGotFourOfferLevel(const CGHeroInstance *, PrimarySkill,
		const newHorizonsHeroes::FourOfferProgressionOffer &, QueryID, bool, QueryID, int) override;
	void heroGotMastery(const newHorizonsHeroes::MasteryOffer &, QueryID) override;
	void heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer &, QueryID) override;
	void heroGotChampionClass(const CGHeroInstance * hero, QueryID id) override;
	void commanderGotLevel(const CCommanderInstance *, std::vector<ui32>, QueryID id) override { reply(id,0); }
	void showBlockingDialog(const std::string &,const std::vector<Component> &,QueryID,int,bool,bool,bool) override;
	void showGarrisonDialog(const CArmedInstance *,const CGHeroInstance *,bool,QueryID id,const MetaString &) override { reply(id,0); }
	void showMapObjectSelectDialog(QueryID,const Component &,const MetaString &,const MetaString &,const std::vector<ObjectInstanceID> &) override;
	void showTeleportDialog(const CGHeroInstance *, TeleportChannelID, TTeleportExitsList, bool, QueryID) override;
	void heroExchangeStarted(ObjectInstanceID,ObjectInstanceID,QueryID id) override;
	void showRecruitmentDialog(const CGDwelling *,const CArmedInstance *,int,QueryID id) override;
	void showTavernWindow(const CGObjectInstance *,const CGHeroInstance *,QueryID id) override { reply(id,0); }
	void showUniversityWindow(const IMarket *,const CGHeroInstance *,QueryID id) override { reply(id,0); }
	void showMarketWindow(const IMarket *,const CGHeroInstance *,QueryID id) override { reply(id,0); }
	std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID &,const BattleStateInfoForRetreat &) override;
};
