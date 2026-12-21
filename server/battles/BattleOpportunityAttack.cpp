/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "BattleVoluntaryMovementHistory.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsLivingInferno.h"
#include "../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../lib/battle/NewHorizonsShroud.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"

namespace
{
bool isStepStopped(const CStack * mover)
{
	return !mover || !mover->alive() || mover->isGhost()
		|| mover->hasBonusOfType(BonusType::BIND_EFFECT)
		|| mover->armorerLastStandEndedActivation;
}

/// Caudal Autotomy: the stack spends its one exemption on this activation's movement.
void shedTail(CGameHandler & gameHandler, const CBattleInfoCallback & battle, const CStack & mover)
{
	auto state = mover.acquireState();
	state->caudalAutotomyActivationSerial = battle.getBattle()->getActivationSerial();
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	UnitChanges unitChange(mover.unitId(), UnitChanges::EOperation::UPDATE);
	unitChange.data = state->save();
	changed.changedStacks.push_back(std::move(unitChange));
	gameHandler.sendAndApply(changed);

	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	MetaString line;
	line.appendRawString(mover.getCount() == 1
		? "Caudal Autotomy: %s sheds its tail and slips away without attacks of opportunity."
		: "Caudal Autotomy: %s shed their tails and slip away without attacks of opportunity.");
	mover.addNameReplacement(line, mover.getCount());
	message.lines.push_back(std::move(line));
	gameHandler.sendAndApply(message);
}

BattleHex nextStepToward(const CBattleInfoCallback & battle, const CStack * mover,
	BattleHex from, BattleHex target, BattleDisplacementCause cause)
{
	if(!mover || !from.isAvailable() || !target.isAvailable() || from == target)
		return BattleHex::INVALID;
	BattleHex best = BattleHex::INVALID;
	int bestDist = BattleHex::getDistance(from, target);
	for(const auto dir : BattleHex::hexagonalDirections())
	{
		const BattleHex adj = from.cloneInDirection(dir, false);
		if(!adj.isAvailable())
			continue;
		if(adj != target && !battle.battleCanForciblyDisplace(mover, adj, cause))
			continue;
		const int d = BattleHex::getDistance(adj, target);
		if(d < bestDist)
		{
			bestDist = d;
			best = adj;
		}
	}
	return best;
}
}

bool BattleActionProcessor::resolveOpportunityAttacksOnLeave(const CBattleInfoCallback & battle,
	const CStack * mover, BattleHex fromPos, BattleHex toPos,
	std::set<uint32_t> & alreadyStruck, bool crossesOccupiedHex)
{
	if(!mover || !mover->alive() || !fromPos.isAvailable() || !toPos.isAvailable() || fromPos == toPos)
		return true;
	const auto provokers = newHorizonsOpportunityAttack::provokersOnLeave(
		battle, *mover, fromPos, toPos, alreadyStruck, crossesOccupiedHex);
	for(const auto * provoker : provokers)
	{
		const CStack * liveMover = battle.battleGetStackByID(mover->unitId());
		const CStack * liveProvoker = provoker ? battle.battleGetStackByID(provoker->unitId()) : nullptr;
		if(isStepStopped(liveMover))
			return false;
		if(!liveProvoker || liveProvoker->armorerLastStandEndedActivation
			|| !newHorizonsOpportunityAttack::canThreaten(battle, *liveProvoker)
			|| !battle.battleCanAttackUnitAction(liveProvoker, liveMover))
			continue;
		alreadyStruck.insert(liveProvoker->unitId());
		{
			auto state = liveProvoker->acquireState();
			++state->opportunityAttacksUsed;
			BattleUnitsChanged changed;
			changed.battleID = battle.getBattle()->getBattleID();
			UnitChanges unitChange(liveProvoker->unitId(), UnitChanges::EOperation::UPDATE);
			unitChange.data = state->save();
			changed.changedStacks.push_back(std::move(unitChange));
			gameHandler->sendAndApply(changed);
		}
		makeAttack(battle, liveProvoker, liveMover,
			{.targetHex = fromPos, .first = true, .counter = true, .retaliation = false, .preemptiveDamagePercent = 100});
		if(isStepStopped(battle.battleGetStackByID(mover->unitId())))
			return false;
	}
	return true;
}

bool BattleActionProcessor::resolveForcedDisplacementSteps(const CBattleInfoCallback & battle,
	const CStack * mover, BattleHex destination, BattleDisplacementCause cause)
{
	if(!mover || !mover->alive() || !destination.isAvailable())
		return false;
	const auto battleID = battle.getBattle()->getBattleID();
	if(!battle.battleCanForciblyDisplace(mover, destination, cause))
		return false;
	std::set<uint32_t> alreadyStruck;
	BattleHex current = mover->getPosition();
	bool movedAny = false;
	for(int guard = 0; guard < 17 && current != destination; ++guard)
	{
		const CStack * liveMover = battle.battleGetStackByID(mover->unitId());
		const BattleHex next = nextStepToward(battle, liveMover, current, destination, cause);
		if(!next.isAvailable())
			break;
		if(liveMover && newHorizonsOpportunityAttack::shedsTail(battle, *liveMover, current, next, alreadyStruck, false))
			shedTail(*gameHandler, battle, *liveMover);
		if(!resolveOpportunityAttacksOnLeave(battle, liveMover, current, next, alreadyStruck, false))
			return movedAny;
		BattleStackMoved step;
		step.battleID = battleID;
		step.stack = mover->unitId();
		step.tilesToMove.insert(next);
		step.displacementCause = cause;
		step.teleporting = true;
		gameHandler->sendAndApply(step);
		current = next;
		movedAny = true;
	}
	return movedAny;
}

bool BattleActionProcessor::commitWalkSegmentWithOpportunityAttacks(const CBattleInfoCallback & battle,
	const CStack * currentUnit, BattleHex dest, const BattleHexArray & tiles, bool voluntary,
	bool provokesOpportunityAttacks, BattleHex & lastCommittedPosition, std::set<uint32_t> & alreadyStruck,
	newHorizonsLivingInferno::Trail & livingInferno, bool & nightProwlerGrantedThisMove,
	MovementResult & result)
{
	if(!currentUnit || tiles.empty())
		return true;
	const bool crossesOccupied = newHorizonsOpportunityAttack::pathCrossesOccupiedHex(battle, *currentUnit, tiles);
	auto flushBatch = [&](const BattleHexArray & batch) -> bool
	{
		if(batch.empty())
			return true;
		const BattleHex previousPosition = currentUnit->getPosition();
		int segmentDistance = 0;
		for(const auto & hex : batch)
		{
			if(hex == lastCommittedPosition)
				continue;
			++segmentDistance;
			lastCommittedPosition = hex;
		}
		if(segmentDistance <= 0)
			return true;
		BattleStackMoved sm;
		sm.battleID = battle.getBattle()->getBattleID();
		sm.stack = currentUnit->unitId();
		result.distance += segmentDistance;
		sm.distance = segmentDistance;
		sm.teleporting = false;
		sm.tilesToMove = batch;
		const bool nightProwlerTriggered = !nightProwlerGrantedThisMove
			&& battle.battleNightProwlerCrossesEnemy(currentUnit, sm.tilesToMove);
		breakSanctuary(battle, currentUnit);
		gameHandler->sendAndApply(sm);
		result.destinationCommitted |= currentUnit->getPosition() == dest;
		battleVoluntaryMovementHistory::record(*gameHandler, battle, *currentUnit, voluntary,
			previousPosition, currentUnit->getPosition(), segmentDistance);
		livingInferno.traverse(previousPosition, sm.tilesToMove, false);
		if(nightProwlerTriggered)
		{
			SetStackEffect effect;
			effect.battleID = battle.getBattle()->getBattleID();
			if(const auto existing = currentUnit->getAllBonuses(CSelector(newHorizonsShroud::isNightProwlerBonus));
				existing && !existing->empty())
			{
				std::vector<Bonus> previous;
				previous.reserve(existing->size());
				for(const auto & bonus : *existing)
					previous.push_back(*bonus);
				effect.toRemove.emplace_back(currentUnit->unitId(), std::move(previous));
			}
			effect.toAdd.emplace_back(currentUnit->unitId(), newHorizonsShroud::nightProwlerDamageBonuses());
			gameHandler->sendAndApply(effect);

			BattleLogMessage message;
			message.battleID = battle.getBattle()->getBattleID();
			MetaString line;
			line.appendRawString("Night Prowler: %s gains +");
			currentUnit->addNameReplacement(line, currentUnit->getCount());
			line.appendNumber(newHorizonsShroud::NIGHT_PROWLER_DAMAGE_PERCENT);
			line.appendRawString("% damage on its next attack this activation.");
			message.lines.push_back(std::move(line));
			gameHandler->sendAndApply(message);
			nightProwlerGrantedThisMove = true;
		}
		if(voluntary)
			resolveOverwatch(battle, currentUnit, previousPosition, currentUnit->getPosition(), crossesOccupied);
		return !isStepStopped(battle.battleGetStackByID(currentUnit->unitId()));
	};

	BattleHexArray batch;
	BattleHex cursor = lastCommittedPosition;
	for(const auto & stepHex : tiles)
	{
		if(stepHex == cursor)
		{
			batch.insert(stepHex);
			continue;
		}
		if(provokesOpportunityAttacks)
		{
			const auto * cursorOccupant = battle.battleGetUnitByPos(cursor, true);
			const bool cursorOccupiedByOther = cursorOccupant && cursorOccupant->unitId() != currentUnit->unitId();
			const auto provokers = newHorizonsOpportunityAttack::provokersOnLeave(
				battle, *currentUnit, cursor, stepHex, alreadyStruck, crossesOccupied);
			if(provokers.empty() && !cursorOccupiedByOther && newHorizonsOpportunityAttack::shedsTail(
				battle, *currentUnit, cursor, stepHex, alreadyStruck, crossesOccupied))
				shedTail(*gameHandler, battle, *currentUnit);
			if(!provokers.empty() && !cursorOccupiedByOther)
			{
				if(!flushBatch(batch))
					return false;
				batch = BattleHexArray();
				if(!resolveOpportunityAttacksOnLeave(battle, currentUnit, cursor, stepHex, alreadyStruck, crossesOccupied))
					return false;
			}
		}
		batch.insert(stepHex);
		cursor = stepHex;
	}
	return flushBatch(batch);
}
