/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleInterface.h"
#include "BattleConsole.h"
#include "BattleStacksController.h"
#include "BattleWindow.h"
#include "../GameEngine.h"
#include "../gui/CursorHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsFrozen.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/texts/CGeneralTextHandler.h"

void BattleInterface::stackActivated(const CStack *stack)
{
	stacksController->stackActivated(stack);
}

void BattleInterface::activeStackReasonChanged(uint32_t stackID, BattleUnitTurnReason reason)
{
	const auto battle = getBattle();
	if(!battle || !battle->getBattle())
		return;

	const auto * activeUnit = battle->battleGetUnitByID(stackID);
	if(activeUnit && reason == BattleUnitTurnReason::AUTOMATIC_ACTION
		&& newHorizonsFrozen::isFrozen(*activeUnit))
	{
		auto message = LIBRARY->generaltexth->translate("new-horizons.combat.frozen.forfeit");
		const auto position = message.find("%creature%");
		if(position != std::string::npos)
			message.replace(position, std::string("%creature%").size(), activeUnit->unitType()->getNamePluralTranslated());
		console->addText(message);
	}
	if(!activeUnit || !newHorizonsMagic::rulesActive(battle->getBattle()->getMagicRules()))
	{
		queueActivationStatus = {};
		if(windowObject)
			windowObject->updateQueue();
		return;
	}

	bool secondWindRecipient = false;
	if(reason == BattleUnitTurnReason::HERO_COMMAND)
	{
		const auto side = battle->playerToSide(battle->battleGetOwner(activeUnit));
		if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
		{
			const auto state = battle->battleGetHeroOrderState(side, HeroCommand::SECOND_WIND);
			secondWindRecipient = state && state->secondWindActive
				&& state->primaryTargetUnitId == activeUnit->unitId();
		}
	}

	newHorizonsQueueActivationStatus::update(queueActivationStatus, activeUnit->unitId(),
		battle->battleGetRound(), reason, secondWindRecipient);
	if(windowObject)
		windowObject->updateQueue();
}

const newHorizonsQueueActivationStatus::Status & BattleInterface::getQueueActivationStatus() const
{
	return queueActivationStatus;
}

void BattleInterface::prepareActivationInput()
{
	// Waiting releases the interface mutex for rendering. Retire the cached
	// actor first so an animation completion cannot restore earlier controls.
	stacksController->clearActiveStack();
	windowObject->blockUI(true);
	ENGINE->cursor().set(Cursor::Combat::BLOCKED);
	waitForAnimations();
}

void BattleInterface::finishActivationInputPreparation()
{
	// Injury presentation runs before its state packet. The ready fence is
	// received after all of those state changes, including a casualty or death.
	waitForAnimations();
	stacksController->clearPresentationSnapshots();
	windowObject->updateQueue();
}

void BattleStacksController::stackActivated(const CStack *stack)
{
	stackToActivate = stack;
	owner.waitForAnimations();
	logAnim->debug("Activating next stack");
	owner.activateStack();
}

void BattleStacksController::clearActiveStack()
{
	stackToActivate = nullptr;
	setActiveStack(nullptr);
}

void BattleStacksController::deactivateStack()
{
	if (!activeStack) {
		return;
	}
	stackToActivate = activeStack;
	setActiveStack(nullptr);
}

void BattleStacksController::activateStack()
{
	if ( !currentAnimations.empty())
		return;

	if ( !stackToActivate)
		return;

	owner.trySetActivePlayer(owner.getBattle()->battleGetActionController(stackToActivate));

	setActiveStack(stackToActivate);
	stackToActivate = nullptr;

	const CStack * s = getActiveStack();
	if(!s)
		return;
}

const CStack* BattleStacksController::getActiveStack() const
{
	return activeStack;
}
