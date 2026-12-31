#pragma once
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/battle/BattleAction.h"
#include "DecisionCensus.h"

class CPlayerBattleCallback;

class HorizonsBattleAI final : public CBattleGameInterface
{
public:
	~HorizonsBattleAI() override;
	void initBattleInterface(std::shared_ptr<Environment>, std::shared_ptr<CBattleCallback>) override;
	void initBattleInterface(std::shared_ptr<Environment>, std::shared_ptr<CBattleCallback>, AutocombatPreferences) override;
	void activeStack(const BattleID &, const CStack *) override;
	void yourTacticPhase(const BattleID &, int) override;
	void actionFinished(const BattleID &, const BattleAction &) override;
	void actionStarted(const BattleID &, const BattleAction &) override;
	void battleActiveStackReasonChanged(const BattleID &, uint32_t stackID, BattleUnitTurnReason reason) override;
	void battleRequestRejected() override;

private:
	std::shared_ptr<CBattleCallback> cb;
	AutocombatPreferences preferences;
	bool previousWait = false;
	/// Battle, round, activation and unit of one prompt.
	using Prompt = std::tuple<BattleID, int, int, uint32_t>;
	std::optional<Prompt> lastHeroOffer;
	struct PendingDeployment
	{
		BattleID battle;
		uint32_t unit;
		BattleHex from;
		bool finalRelocation;
	};
	std::optional<PendingDeployment> pendingDeployment;
	/// Stacks this tactics phase has placed; each moves at most once.
	std::set<uint32_t> settledStacks;
	void relocateNext(const BattleID &);
	/// The unit whose prompt the server returned after refusing the last request for it.
	std::optional<uint32_t> rejectedUnit;
	int rejections = 0;
	std::optional<HeroCommand> lastOrder;
	std::set<HeroCommand> refusedOrders;
	/// The last request of this prompt was an action of the hero.
	bool heroRequestPending = false;
	horizonsCombat::DecisionCensus census;
	void leaveHeroOut(const BattleID &, const CStack &, const Prompt &);
	void recoverFromRejection(const BattleID &, const CPlayerBattleCallback &, const CStack &);
};
