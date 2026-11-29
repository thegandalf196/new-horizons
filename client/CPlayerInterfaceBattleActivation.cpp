/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CPlayerInterface.h"
#include "GameInstance.h"
#include "battle/BattleInterface.h"

void CPlayerInterface::battleActiveStackReasonChanged(const BattleID & battleID, uint32_t stackID, BattleUnitTurnReason reason)
{
	if(GAME->interface() != this || (isAutoFightOn && !battleInt))
		return;

	if(!battleInt || battleInt->getBattleID() != battleID)
		return;

	battleInt->activeStackReasonChanged(stackID, reason);
}

void CPlayerInterface::battleActivationPreparationStarted(const BattleID & battleID)
{
	if(GAME->interface() != this || (isAutoFightOn && !battleInt))
		return;
	if(battleInt && battleInt->getBattleID() == battleID)
		battleInt->prepareActivationInput();
}

void CPlayerInterface::battleActivationPreparationFinished(const BattleID & battleID)
{
	if(GAME->interface() != this || (isAutoFightOn && !battleInt))
		return;
	if(battleInt && battleInt->getBattleID() == battleID)
		battleInt->finishActivationInputPreparation();
}

