/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HorizonsBattleAI.h"
#include "HeroActions.h"
#include "RejectionRecovery.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsCrisisCommand.h"
#include "../../lib/callback/CBattleCallback.h"

void HorizonsBattleAI::battleActiveStackReasonChanged(const BattleID &, uint32_t stackID, BattleUnitTurnReason reason)
{
	// Every prompt is announced with its reason. ACTION_REJECTED returns the same
	// prompt after the server refused the request this controller sent for it.
	if(reason == BattleUnitTurnReason::ACTION_REJECTED)
	{
		rejectedUnit = stackID;
		++rejections;
		return;
	}
	rejectedUnit.reset();
	rejections = 0;
	heroRequestPending = false;
	refusedOrders.clear();
}

void HorizonsBattleAI::leaveHeroOut(const BattleID & battleID, const CStack & stack, const Prompt & prompt)
{
	// The creature has not lost its activation: it does what it would do without a hero.
	logAi->warn("HorizonsBattleAI battle=%d: the server refused the hero's action, unit %d acts without it",
		battleID.getNum(), stack.unitId());
	lastHeroOffer = prompt;
	rejections = 0;
}

void HorizonsBattleAI::recoverFromRejection(const BattleID & battleID, const CPlayerBattleCallback & battle, const CStack & stack)
{
	const auto side = battle.battleGetMySide();
	logAi->warn("HorizonsBattleAI battle=%d side=%d: the server refused the request for unit %d (%d in a row)",
		battleID.getNum(), static_cast<int>(side), stack.unitId(), rejections);
	if(lastOrder)
		refusedOrders.insert(*std::exchange(lastOrder, std::nullopt));
	const bool crisis = battle.getBattle()->getCrisisCommandState().chooser() == side;
	const bool continuation = stack.dreadCavalryState.pending || stack.rangedFollowUpDamagePercent > 0
		|| stack.pursuitMovementRemaining > 0;
	if(horizonsCombat::orderRequired(battle) && !crisis)
	{
		// Battle Plan and Double Command accept nothing but an Order: offer another one.
		if(auto order = horizonsCombat::orderExcept(battle, stack, refusedOrders))
		{
			lastOrder = order->command;
			cb->battleMakeSpellAction(battleID, *order);
			return;
		}
	}
	else if(rejections <= (crisis || continuation ? 1 : 2))
	{
		// Defend always suits an ordinary activation. NO_ACTION declines a Crisis
		// choice, closes a continuation, and is the second resort elsewhere.
		auto fallback = rejections == 1 && !crisis && !continuation
			? BattleAction::makeDefend(&stack) : BattleAction::makeNoAction(&stack);
		if(crisis)
			fallback.side = side;
		cb->battleMakeUnitAction(battleID, fallback);
		return;
	}
	if(rejections <= 4 && battle.battleCanFlee())
	{
		logAi->error("HorizonsBattleAI battle=%d side=%d: no fallback for unit %d was accepted, retreating",
			battleID.getNum(), static_cast<int>(side), stack.unitId());
		cb->battleMakeUnitAction(battleID, BattleAction::makeRetreat(side));
		return;
	}
	// Stop answering instead of repeating a refused request without end.
	logAi->error("HorizonsBattleAI battle=%d side=%d: no legal action is left for unit %d",
		battleID.getNum(), static_cast<int>(side), stack.unitId());
}
