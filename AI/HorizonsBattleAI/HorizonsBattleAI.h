#pragma once
#include "../../lib/callback/CBattleGameInterface.h"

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

private:
	std::shared_ptr<CBattleCallback> cb;
	AutocombatPreferences preferences;
	bool previousWait = false;
	std::optional<std::tuple<BattleID, int, int, uint32_t>> lastHeroOffer;
	struct PendingDeployment
	{
		BattleID battle;
		uint32_t unit;
		BattleHex from;
		bool finalRelocation;
	};
	std::optional<PendingDeployment> pendingDeployment;
};
