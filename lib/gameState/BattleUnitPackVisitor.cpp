/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CombatDestructionAftermath.h"
#include "../battle/CartReliquary.h"
#include "../battle/GraveDustBodyCleanup.h"
#include "../battle/NewHorizonsElementalRebirth.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../networkPacks/PacksForClientBattle.h"

void BattleStatePackVisitor::visitStacksInjured(StacksInjured & pack)
{
	newHorizonsGraveDust::cleanupBodyChanges(battleState, pack.stacks);
	for(const BattleStackAttacked & stack : pack.stacks)
	{
		battleState.updateUnit(stack.newState.id, stack.newState.data, stack.newState.healthDelta);
	}
	const auto deaths = battleDestructionAftermath::cartDeathCandidates(pack.stacks);
	if(const auto * callback = dynamic_cast<const CBattleInfoCallback *>(&battleState); callback && !deferCartDestruction)
		newHorizonsCartEffects::resolveDestroyed(battleState, *callback, deaths);
}

void BattleStatePackVisitor::visitBattleUnitsChanged(BattleUnitsChanged & pack)
{
	pack.validateRebirthChainShape();
	pack.validatePhoenixSparkShape();
	if(pack.phoenixSparkConsumption)
	{
		newHorizonsElementalRebirth::validatePhoenixSparkConsumption(battleState, *pack.phoenixSparkConsumption);
		battleState.setPhoenixSparkUsed(pack.phoenixSparkConsumption->side, true);
		return;
	}
	if(pack.rebirthChainConsumption)
	{
		if(pack.rebirthChainConsumption->rollback)
		{
			newHorizonsElementalRebirth::validateChainRollback(battleState, *pack.rebirthChainConsumption);
			battleState.removeUnit(pack.rebirthChainConsumption->spawnUnitId);
			battleState.setRebirthChainUsed(pack.rebirthChainConsumption->side, false);
			return;
		}
		battle::UnitInfo output;
		output.load(pack.changedStacks.front().id, pack.changedStacks.front().data);
		newHorizonsElementalRebirth::validateChainConsumption(battleState, *pack.rebirthChainConsumption, output);
		battleState.setRebirthChainUsed(pack.rebirthChainConsumption->side, true);
		try
		{
			battleState.addUnit(output.id, pack.changedStacks.front().data);
		}
		catch(...)
		{
			battleState.setRebirthChainUsed(pack.rebirthChainConsumption->side, false);
			throw;
		}
		return;
	}
	const auto cartDeaths = battleDestructionAftermath::cartDeathCandidates(pack.changedStacks);
	for(auto & elem : pack.changedStacks)
	{
		switch(elem.operation)
		{
			case BattleChanges::EOperation::UPDATE:
				battleState.updateUnit(elem.id, elem.data, elem.healthDelta);
				break;
			case BattleChanges::EOperation::REMOVE:
				battleState.removeUnit(elem.id);
				break;
			case BattleChanges::EOperation::ADD:
				battleState.addUnit(elem.id, elem.data);
				break;
			default:
				throw std::runtime_error("Unknown unit operation");
				break;
		}
	}
	if(const auto * callback = dynamic_cast<const CBattleInfoCallback *>(&battleState); callback && !deferCartDestruction)
		newHorizonsCartEffects::resolveDestroyed(battleState, *callback, cartDeaths);
}

void BattleStatePackVisitor::visitBattleStalemateStateChanged(BattleStalemateStateChanged & pack)
{
	if(pack.battleID != battleState.getBattleID())
		throw std::runtime_error("Stalemate state for another battle");
	battleState.setStalemateState(pack.state);
}

void BattleStatePackVisitor::visitBattleCartEffectStateChanged(BattleCartEffectStateChanged & pack)
{
	pack.validateAgainst(battleState);
	battleState.setCartEffectState(pack.side, pack.state);
}
