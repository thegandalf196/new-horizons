/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleFlowProcessor.h"
#include "BattleActivationEffects.h"
#include "BattleTentRiders.h"
#include "BattleCartIgnition.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/NewHorizonsFrozen.h"
#include "../../lib/battle/NewHorizonsStun.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#ifdef NH_OWNED_PREPARATION_SIMULATION_AUDIT
#include "../tests/OwnedPreparationAudit.h"
#endif

namespace
{
bool shouldTriggerFireWall(const CBattleInfoCallback & battle, const battle::Unit & stack, BattleUnitTurnReason reason)
{
	if(!stack.alive())
		return false;
	bool secondWind = false;
	if(reason == BattleUnitTurnReason::HERO_COMMAND)
	{
		const auto side = battle.playerToSide(battle.battleGetOwner(&stack));
		if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
			if(const auto state = battle.getBattle()->getHeroOrderState(side, HeroCommand::SECOND_WIND))
				secondWind = state->secondWindActive && state->primaryTargetUnitId == stack.unitId();
	}
	return reason == BattleUnitTurnReason::TURN_QUEUE || reason == BattleUnitTurnReason::MORALE
		|| reason == BattleUnitTurnReason::REDUCED_EXTRA_ACTIVATION || secondWind;
}
}

bool BattleFlowProcessor::setActiveStack(const CBattleInfoCallback & battle, const battle::Unit * stack, BattleUnitTurnReason reason)
{
	assert(stack);
	const auto stunBattleID = battle.getBattle()->getBattleID();
	const auto stunUnitID = stack->unitId();
	const auto * stunBattleOwner = gameHandler->gameState().getBattle(stunBattleID);
	const auto reacquire = [&]() -> const battle::Unit *
	{
		const auto * current = gameHandler->gameState().getBattle(stunBattleID);
		return current && current == stunBattleOwner ? current->battleGetUnitByID(stunUnitID) : nullptr;
	};
	const bool stunnedActivation = newHorizonsStun::forfeitsActivation(battle, *stack, reason);
	if(newHorizonsFrozen::isFrozen(*stack) && reason != BattleUnitTurnReason::TURN_QUEUE
		&& reason != BattleUnitTurnReason::AUTOMATIC_ACTION)
	{
		clearReducedActivation(battle, stack->unitId());
		const auto side = battle.playerToSide(battle.battleGetOwner(stack));
		if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
			if(const auto sw = battle.getBattle()->getHeroOrderState(side, HeroCommand::SECOND_WIND);
				sw && sw->secondWindActive && sw->primaryTargetUnitId == stack->unitId())
				if(const auto * state = dynamic_cast<const BattleInfo *>(battle.getBattle()))
					if(const_cast<BattleInfo *>(state)->setHeroOrderSecondWindActive(side, false))
						publishHeroOrderState(battle, side);
		activateNextStack(battle);
		return true;
	}
	BattleSetActiveStack sas;
	sas.battleID = stunBattleID;
	sas.stack = stunUnitID;
	sas.reason = reason;
	sas.preparingActivation = reason != BattleUnitTurnReason::AUTOMATIC_ACTION && reason != BattleUnitTurnReason::CRISIS_RESUME;
	gameHandler->sendAndApply(sas);
	const auto preparationSerial = battle.getBattle()->getActivationSerial();
	if(battle.battleBeginsActivation(stack, reason))
	{
		newHorizonsEquipment::beginTentRecipientActivation(*gameHandler, battle, *stack, reason);
		newHorizonsCartEffects::beginIgnitionActivation(*gameHandler, battle, *stack, reason);
		battleActivationEffects::apply(gameHandler, battle, stack, reason);
	}
	stack = reacquire();
	if(!stack)
	{
		if(const auto * current = gameHandler->gameState().getBattle(stunBattleID); stunnedActivation && current && current == stunBattleOwner)
			completeStunnedActivation(*current, stunUnitID);
		return true;
	}
	if(shouldTriggerFireWall(battle, *stack, reason) && activationFireWallCoversUnit(battle, *stack))
		battle.handleStationaryObstacleTriggersForUnit(*gameHandler->spellEnv, *stack);
	stack = reacquire();
	if(!stack)
	{
		if(const auto * current = gameHandler->gameState().getBattle(stunBattleID); stunnedActivation && current && current == stunBattleOwner)
			completeStunnedActivation(*current, stunUnitID);
		return true;
	}
	if(stunnedActivation)
	{
		const auto * current = gameHandler->gameState().getBattle(stunBattleID);
		if(!current || current != stunBattleOwner || !current->battleGetUnitByID(stunUnitID)) return true;
		clearReducedActivation(*current, stunUnitID);
		if(const auto * unit = reacquire())
			newHorizonsCartEffects::completeIgnitionActivation(*gameHandler, *gameHandler->gameState().getBattle(stunBattleID), *unit, false);
		current = gameHandler->gameState().getBattle(stunBattleID);
		if(!current || current != stunBattleOwner || !current->battleGetUnitByID(stunUnitID)) return true;
		completeStunnedActivation(*current, stunUnitID);
		return true;
	}
#ifdef NH_OWNED_PREPARATION_SIMULATION_AUDIT
	if(const auto * current = gameHandler->gameState().getBattle(stunBattleID))
		if(const auto * actor = current->battleGetUnitByID(stunUnitID))
			ownedPreparationAudit::afterActivation(*gameHandler, *current, *actor);
#endif
	const auto * readyBattle = gameHandler->gameState().getBattle(stunBattleID);
	const auto * readyUnit = reacquire();
	if(!readyBattle || readyBattle != stunBattleOwner)
		return true;
	if(sas.preparingActivation && readyUnit && readyUnit->alive() && !readyUnit->isGhost())
	{
		if(readyBattle->activeStack != stunUnitID || readyBattle->getActivationSerial() != preparationSerial
			|| readyBattle->getPendingActivationInputSerial() != preparationSerial)
			return true;
		BattleSetActiveStack ready;
		ready.battleID = stunBattleID;
		ready.stack = stunUnitID;
		ready.reason = BattleUnitTurnReason::ACTIVATION_READY;
		ready.readyActivationSerial = preparationSerial;
		gameHandler->sendAndApply(ready);
	}
	return false;
}
