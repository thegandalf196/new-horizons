#include "StdInc.h"
#include "HorizonsBattleAI.h"
#include "HeroActions.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/callback/CBattleCallback.h"

namespace
{
double positionValue(const battle::Unit & unit, BattleHex pos, const battle::Units & enemies)
{
	double pressure = 0;
	int nearest = GameConstants::BFIELD_WIDTH;
	for(const auto * enemy : enemies)
	{
		if(!enemy->getPosition().isAvailable() || enemy->isInvincible())
			continue;
		const int distance = BattleHex::getDistance(pos, enemy->getPosition());
		nearest = std::min(nearest, distance);
		if(!enemy->isShooter() && distance <= static_cast<int>(enemy->getMovementRange(0)) + 1)
			pressure = std::max(pressure, horizonsCombat::healthValue(*enemy, enemy->getAvailableHealth()));
	}
	const double strength = horizonsCombat::healthValue(unit, unit.getAvailableHealth());
	const double distanceValue = unit.isShooter() ? std::min(7, nearest) * 0.015 : -nearest * 0.025;
	return strength * distanceValue - std::min(pressure, strength) * (unit.isShooter() ? 0.35 : 0.12);
}
}

void HorizonsBattleAI::yourTacticPhase(const BattleID & battleID, int)
{
	const auto state = cb->getBattle(battleID);
	const auto side = state->battleGetMySide();
	if(state->battleGetTacticDist() <= 0 || side != state->battleGetTacticsSide())
		return;
	logAi->debug("HorizonsBattleAI deployment battle=%d side=%d distance=%d", battleID.getNum(), static_cast<int>(side), static_cast<int>(state->battleGetTacticDist()));
	const auto enemies = state->battleAliveUnits(CBattleInfoEssentials::otherSide(side));
	const bool finalRelocation = state->getBattle()->getDeploymentState().isFinalRelocation();
	BattleAction best = BattleAction::makeEndOFTacticPhase(side);
	pendingDeployment.reset();
	double gain = 0;
	if(preferences.enableTacticsUsage && !enemies.empty())
		for(const auto * unit : state->battleAliveUnits(side))
		{
			if(!unit->getPosition().isAvailable() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
				continue;
			const double current = positionValue(*unit, unit->getPosition(), enemies);
			for(const auto tile : state->battleGetAvailableHexes(unit, false))
			{
				if(tile == unit->getPosition() || !state->isInTacticRange(tile, *unit))
					continue;
				const double improvement = positionValue(*unit, tile, enemies) - current;
				if(improvement > gain)
				{
					gain = improvement;
					best = BattleAction::makeMove(unit, tile);
					pendingDeployment = PendingDeployment{battleID, unit->unitId(), unit->getPosition(), finalRelocation};
				}
			}
		}
	cb->battleMakeTacticAction(battleID, best);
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
	cb->battleMakeTacticAction(battleID, BattleAction::makeEndOFTacticPhase(state->battleGetMySide()));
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
