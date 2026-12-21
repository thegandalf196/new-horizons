/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/callback/CAdventureAI.h"
#include "AdventurePlanner.h"

class HorizonsAI final : public CAdventureAI
{
	std::shared_ptr<CCallback> cb;
	bool playing = false, inMovement = false, inCombat = false, skipGovernors = false;
	bool submitting = false, ending = false;
	int actions = 0;
	/// A query answer in flight. A rejected one is sent again with `fallback`.
	struct Answer
	{
		enum class Kind { SELECTION, MASTERY, ENHANCEMENT };
		QueryID query;
		int choice = 0, fallback = 0;
		Kind kind = Kind::SELECTION;
		ObjectInstanceID hero = ObjectInstanceID::NONE;
		int64_t serial = 0;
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
	ObjectInstanceID movingHero = ObjectInstanceID::NONE;
	std::optional<horizons::Advance> route;
	int3 origin;
	void advance();
	void reply(QueryID id, int answer, int fallback = 0);
	bool submit(Answer answer);
	void settleAnswer(Answer answer, bool accepted);
	void settleEndTurn(bool accepted);
	void settleCommand(int request, bool accepted);
	bool commandHero();
	bool poolArmies();
	void dispatch(const CGHeroInstance & hero);
	bool landTraveler();
	void reconcileMove();
public:
	void initGameInterface(std::shared_ptr<Environment>, std::shared_ptr<CCallback>) override;
	std::string getBattleAIName() const override;
	void yourTurn(QueryID) override;
	void heroMoved(const TryMoveHero &, bool) override;
	void requestSent(const CPackForServer *, int id) override;
	void requestRealized(PackageApplied *) override;
	void playerBlocked(int reason, bool start) override;
	void battleEnded() override;
	void battleEnd(const BattleID &, const BattleResult *, QueryID) override;
	void playerEndsTurn(PlayerColor p) override;
	void finish() override;
	void heroGotLevel(const CGHeroInstance *, PrimarySkill, std::vector<SecondarySkill> &,
		const std::vector<newHorizonsHeroes::PerkOfferCandidate> &, QueryID) override;
	void heroGotFourOfferLevel(const CGHeroInstance *, PrimarySkill,
		const newHorizonsHeroes::FourOfferProgressionOffer &, QueryID, bool, QueryID, int) override;
	void heroGotMastery(const newHorizonsHeroes::MasteryOffer &, QueryID) override;
	void heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer &, QueryID) override;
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
