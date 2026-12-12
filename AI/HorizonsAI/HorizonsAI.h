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
	std::set<int> pending;
	std::optional<int> governanceReceipt;
	std::set<std::pair<ObjectInstanceID,int>> townAttempts;
	std::map<ObjectInstanceID,horizons::HeroCampaign> campaigns;
	std::set<ObjectInstanceID> resting;
	ObjectInstanceID movingHero = ObjectInstanceID::NONE;
	std::optional<horizons::Advance> route;
	int3 origin;
	void advance();
	void reply(QueryID id, int answer);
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
