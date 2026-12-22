#include "StdInc.h"
#include "HorizonsBattleAI.h"
#include "DeploymentPlan.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/callback/CBattleCallback.h"

void HorizonsBattleAI::yourTacticPhase(const BattleID & battleID, int)
{
	const auto state = cb->getBattle(battleID);
	const auto side = state->battleGetMySide();
	if(state->battleGetTacticDist() <= 0 || side != state->battleGetTacticsSide())
		return;
	logAi->debug("HorizonsBattleAI deployment battle=%d side=%d distance=%d", battleID.getNum(), static_cast<int>(side), static_cast<int>(state->battleGetTacticDist()));
	settledStacks.clear();
	relocateNext(battleID);
}

void HorizonsBattleAI::relocateNext(const BattleID & battleID)
{
	const auto state = cb->getBattle(battleID);
	pendingDeployment.reset();
	const auto move = preferences.enableTacticsUsage ? horizonsCombat::nextRelocation(*state, settledStacks) : std::nullopt;
	const auto * unit = move ? state->battleGetUnitByID(move->stackNumber) : nullptr;
	if(!unit)
	{
		cb->battleMakeTacticAction(battleID, BattleAction::makeEndOFTacticPhase(state->battleGetMySide()));
		return;
	}
	settledStacks.insert(unit->unitId());
	pendingDeployment = PendingDeployment{battleID, unit->unitId(), unit->getPosition(),
		state->getBattle()->getDeploymentState().isFinalRelocation()};
	cb->battleMakeTacticAction(battleID, *move);
}

void HorizonsBattleAI::actionFinished(const BattleID & battleID, const BattleAction & action)
{
	if(!pendingDeployment || pendingDeployment->battle != battleID || action.actionType != EActionType::WALK
		|| pendingDeployment->unit != action.stackNumber)
		return;
	const auto completed = *pendingDeployment;
	pendingDeployment.reset();
	const auto state = cb->getBattle(battleID);
	if(state->battleGetTacticDist() <= 0 || state->battleGetTacticsSide() != state->battleGetMySide())
		return;
	const auto * unit = state->battleGetUnitByID(action.stackNumber);
	if(completed.finalRelocation && (!unit || unit->getPosition() != completed.from))
		return;
	if(completed.finalRelocation)
		cb->battleMakeTacticAction(battleID, BattleAction::makeEndOFTacticPhase(state->battleGetMySide()));
	else
		relocateNext(battleID);
}

void HorizonsBattleAI::battleRequestRejected()
{
	// A refused relocation produces neither actionFinished nor a new prompt, so
	// the phase would never end. Close it without the move.
	if(!pendingDeployment)
		return;
	const auto refused = *std::exchange(pendingDeployment, std::nullopt);
	const auto state = cb->getBattle(refused.battle);
	if(state->battleGetTacticDist() <= 0 || state->battleGetTacticsSide() != state->battleGetMySide())
		return;
	logAi->warn("HorizonsBattleAI battle=%d: the server refused the deployment of unit %d, ending the phase",
		refused.battle.getNum(), refused.unit);
	cb->battleMakeTacticAction(refused.battle, BattleAction::makeEndOFTacticPhase(state->battleGetMySide()));
}
