/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "BattleBeastEffects.h"
#include "../../lib/battle/HoldingStance.h"
#include "BattleMaintenanceRecovery.h"
#include "BattlecraftMasteryAward.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/NewHorizonsArmorer.h"
#include "../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../lib/battle/NewHorizonsRampartSpecialties.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/battle/StrikeAftermath.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/ISpellMechanics.h"

namespace
{
bool hasPostMoveClosingAction(const CBattleInfoCallback & battle, const CStack * stack)
{
	if(!stack || !stack->alive() || !stack->canMove())
		return false;
	const auto pos = stack->getPosition();
	if(!pos.isValid())
		return false;
	const auto ownerSide = stack->unitSide();
	const auto enemies = battle.battleGetUnitsIf([&](const battle::Unit * unit)
	{
		return unit && unit->alive() && !unit->isGhost() && unit->unitSide() != ownerSide;
	});
	const bool canShoot = battle.battleCanShoot(stack);
	for(const auto * enemy : enemies)
	{
		if(canShoot && battle.battleCanShootAction(stack, enemy->getPosition()))
			return true;
		if(battle.battleCanAttackUnitAction(stack, enemy) && battle.isMeleeAttackPossible(stack, enemy, pos))
			return true;
	}
	if(stack->canCast() && stack->hasBonusOfType(BonusType::SPELLCASTER)
		&& !stack->hasBonusOfType(BonusType::FORGETFULL))
	{
		if(stack->hasBonusOfType(BonusType::RANDOM_SPELLCASTER))
			return true;
		const auto allUnits = battle.battleGetUnitsIf([](const battle::Unit * unit) { return unit != nullptr; });
		for(const auto bl = stack->getBonusesOfType(BonusType::SPELLCASTER); const auto & bonus : *bl)
		{
			const auto spellId = bonus->subtype.as<SpellID>();
			const CSpell * spell = spellId.hasValue() ? spellId.toSpell() : nullptr;
			if(!spell)
				continue;
			spells::BattleCast cast(&battle, stack, spells::Mode::CREATURE_ACTIVE, spell);
			cast.setSpellLevel(std::max(0, bonus->val));
			if(!spell->canBeCast(&battle, spells::Mode::CREATURE_ACTIVE, stack))
				continue;
			const auto mechanics = spell->battleMechanics(&cast);
			if(!mechanics)
				continue;
			if(spell->getTargetType() == spells::AimType::NOTHING || spell->getTargetType() == spells::AimType::LOCATION)
				return true;
			for(const auto * unit : allUnits)
				if(mechanics->canBeCastAt(spells::Target(1, spells::Destination(unit))))
					return true;
		}
	}
	return false;
}
}

bool BattleActionProcessor::doDefendAction(const CBattleInfoCallback & battle, const BattleAction & ba)
{
	const CStack * stack = battle.battleGetStackByID(ba.stackNumber);

	if (!canStackAct(battle, stack))
		return false;
	const bool holding = !stack->movedDefendStance;
	// A Brittle unit that already moved can close its activation with no stance.
	if(!holding && newHorizonsRampart::brittlePermille(*stack) > 0)
	{
		auto state = stack->acquireState();
		state->defending = false;
		state->movedDefendStance = false;
		state->movedThisActivation = false;
		BattleUnitsChanged stateChanged;
		stateChanged.battleID = battle.getBattle()->getBattleID();
		UnitChanges stateUpdate(stack->unitId(), UnitChanges::EOperation::UPDATE);
		stateUpdate.data = state->save();
		stateChanged.changedStacks.push_back(std::move(stateUpdate));
		gameHandler->sendAndApply(stateChanged);
		return true;
	}
	return applyDefendStance(battle, stack, true, holding);
}

bool BattleActionProcessor::applyDefendStance(const CBattleInfoCallback & battle, const CStack * stack,
	bool voluntary, bool holding)
{
	if(!stack)
		return false;
	const auto prepared = strikeAftermath::defendStance(battle, *stack, holding);
	if(!prepared)
		return false;
	const auto & stance = *prepared;

	//defensive stance, TODO: filter out spell boosts from bonus (stone skin etc.)
	SetStackEffect sse;
	sse.battleID = battle.getBattle()->getBattleID();
	sse.toUpdate.emplace_back(stack->unitId(), stance.bonuses);
	if(holding && stance.holdFastBonus)
		sse.toAdd.emplace_back(stack->unitId(),
			std::vector<Bonus>{*stance.holdFastBonus});
	gameHandler->sendAndApply(sse);

	// Publish the explicit provenance alongside the bonuses.  This is a state
	// update, not a client-side mutation, and therefore survives save/load and
	// hypothetical battle copies just like the rest of CUnitState.
	auto state = stack->acquireState();
	state->defending = true;
	state->movedDefendStance = !holding;
	state->movedThisActivation = false;
	state->defensiveStanceMeleeBonus = stance.meleeDefenseBonus;
	state->defensiveStanceRangedBonus = stance.rangedDefenseBonus;
	if(!voluntary)
		state->armorerLastStandDefending = true;
	BattleUnitsChanged stateChanged;
	stateChanged.battleID = battle.getBattle()->getBattleID();
	UnitChanges stateUpdate(stack->unitId(), UnitChanges::EOperation::UPDATE);
	stateUpdate.data = state->save();
	stateChanged.changedStacks.push_back(std::move(stateUpdate));
	gameHandler->sendAndApply(stateChanged);

	if(!holding)
		return true;

	battleMaintenanceRecovery::onDefend(*gameHandler, battle, *stack, voluntary && voluntaryMovementAction);
	battleBeastEffects::onHold(*gameHandler, battle, *stack);

	if(voluntary)
		battlecraftMasteryAward::apply(*gameHandler, battle, stack, BattlecraftMasteryAction::DEFEND);

	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();

	MetaString text;
	stack->addText(text, EMetaText::GENERAL_TXT, 120);
	stack->addNameReplacement(text);
	text.replaceNumber(stance.defenseIncrease);

	message.lines.push_back(text);
	if(newHorizonsCombatSkills::paviseReductionPercent(battle.battleGetOwnerHero(stack)) > 0)
	{
		MetaString paviseText;
		paviseText.appendRawString("%s braces behind a Pavise, reducing ranged physical creature damage by 25% while Holding.");
		stack->addNameReplacement(paviseText);
		message.lines.push_back(std::move(paviseText));
	}
	if(stance.holdFastApplied)
	{
		MetaString holdFastText;
		holdFastText.appendRawString("Hold Fast lets %s treat negative Morale as 0 until its next Creature Activation.");
		stack->addNameReplacement(holdFastText);
		message.lines.push_back(std::move(holdFastText));
	}

	if(!voluntary)
	{
		MetaString line;
		line.appendRawString("Last Stand leaves %s at 1 HP and immediately puts it into a Holding stance.");
		stack->addNameReplacement(line);
		message.lines.push_back(std::move(line));
	}
	gameHandler->sendAndApply(message);

	processBattleEventTriggers(battle, CombatEventType::DEFEND, stack, nullptr);
	return true;
}

bool BattleActionProcessor::validatePostMoveAction(const CBattleInfoCallback & battle,
	const BattleAction & ba, const CStack * stack)
{
	if(!stack || !stack->hasMovedThisActivation() || !ba.isUnitAction())
		return true;
	if(ba.actionType == EActionType::WAIT)
	{
		gameHandler->complain("Unit cannot Wait after moving.");
		return false;
	}
	if(ba.actionType == EActionType::WALK)
	{
		gameHandler->complain("Unit has already moved this activation.");
		return false;
	}
	if(ba.actionType == EActionType::DEMONIC_GATING)
	{
		gameHandler->complain("Unit cannot open a Demonic Gate after moving.");
		return false;
	}
	if(ba.actionType == EActionType::WALK_AND_ATTACK)
	{
		const auto target = ba.getTarget(&battle);
		if(target.size() >= 2 && target.at(0).hexValue != stack->getPosition())
		{
			gameHandler->complain("Unit has already moved this activation; attack from current hex only.");
			return false;
		}
	}
	return true;
}

void BattleActionProcessor::finishUnifiedWalkActivation(const CBattleInfoCallback & battle, uint32_t stackNumber,
	const BattleHex & startingPosition, bool requestedStationary, bool allowContinuation)
{
	const auto * movedStack = battle.battleGetStackByID(stackNumber, false);
	if(!movedStack || !movedStack->alive() || !movedStack->canMove() || battle.battleIsFinished()
		|| armorerLastStandEndedActivation(movedStack))
		return;
	if(requestedStationary && movedStack->getPosition() == startingPosition)
	{
		// Zero-length move to own hex counts as Holding.
		applyDefendStance(battle, movedStack, true, true);
		return;
	}
	if(movedStack->getPosition() == startingPosition)
	{
		// Stopped at starting hex (e.g. Dendroid root AoO or obstacle): basic Defend, not Holding,
		// unless the stack Holds even after moving (Patient Stalkers).
		applyDefendStance(battle, movedStack, true, holdingStance::holdsOnDefend(*movedStack, true));
		return;
	}
	if(allowContinuation && hasPostMoveClosingAction(battle, movedStack))
	{
		auto state = movedStack->acquireState();
		state->movedThisActivation = true;
		BattleUnitsChanged stateChanged;
		stateChanged.battleID = battle.getBattle()->getBattleID();
		UnitChanges stateUpdate(movedStack->unitId(), UnitChanges::EOperation::UPDATE);
		stateUpdate.data = state->save();
		stateChanged.changedStacks.push_back(std::move(stateUpdate));
		gameHandler->sendAndApply(stateChanged);
		return;
	}
	// No closing action other than Defend (or forced/automatic move): end in basic Defend, or
	// Holding under Patient Stalkers. Brittle units fail defendStance() cleanly with no stance.
	applyDefendStance(battle, movedStack, true, holdingStance::holdsOnDefend(*movedStack, true));
}

void BattleActionProcessor::clearMovedThisActivation(const CBattleInfoCallback & battle, uint32_t stackNumber)
{
	const auto * stack = battle.battleGetStackByID(stackNumber, false);
	if(!stack || !stack->hasMovedThisActivation())
		return;
	auto state = stack->acquireState();
	state->movedThisActivation = false;
	BattleUnitsChanged stateChanged;
	stateChanged.battleID = battle.getBattle()->getBattleID();
	UnitChanges stateUpdate(stack->unitId(), UnitChanges::EOperation::UPDATE);
	stateUpdate.data = state->save();
	stateChanged.changedStacks.push_back(std::move(stateUpdate));
	gameHandler->sendAndApply(stateChanged);
}

bool BattleActionProcessor::doWalkAction(const CBattleInfoCallback & battle, const BattleAction & ba)
{
	const CStack * stack = battle.battleGetStackByID(ba.stackNumber);
	battle::Target target = ba.getTarget(&battle);
	const bool pursuitContinuation = stack && stack->pursuitMovementRemaining > 0;
	const auto & deployment = battle.getBattle()->getDeploymentState();
	const bool finalRelocation = deployment.independent && deployment.isFinalRelocation()
		&& ba.side == deployment.activeSide();
	const auto startingPosition = stack ? stack->getPosition() : BattleHex::INVALID;

	if (!canStackAct(battle, stack))
		return false;

	if(target.empty())
	{
		gameHandler->complain("Destination required for move action.");
		return false;
	}

	processBattleEventTriggers(battle, CombatEventType::BEFORE_MOVE, stack, nullptr);

	auto movementResult = moveStack(battle, ba.stackNumber, target.at(0).hexValue, voluntaryMovementAction);
	if (movementResult.invalidRequest)
	{
		gameHandler->complain("Stack failed movement!");
		return false;
	}
	if(finalRelocation)
	{
		const auto * movedStack = battle.battleGetStackByID(ba.stackNumber, false);
		if(movedStack && movedStack->alive() && movedStack->getPosition() == startingPosition)
		{
			gameHandler->complain("Final deployment relocation did not change the stack's position!");
			return false;
		}
	}
	if(pursuitContinuation)
	{
		setPursuitMovementRemaining(battle, stack, 0);
		BattleLogMessage message;
		message.battleID = battle.getBattle()->getBattleID();
		MetaString line;
		line.appendRawString("%s use post-attack movement to move ");
		stack->addNameReplacement(line, stack->getCount());
		line.appendNumber(movementResult.distance);
		line.appendRawString(movementResult.distance == 1 ? " hex." : " hexes.");
		message.lines.push_back(std::move(line));
		gameHandler->sendAndApply(message);
	}
	processBattleEventTriggers(battle, CombatEventType::AFTER_MOVE, stack, nullptr);
	if(!battle.battleTacticDist() && !finalRelocation && !pursuitContinuation)
	{
		const bool requestedStationary = !movementResult.obstacleHit && target.at(0).hexValue == startingPosition;
		finishUnifiedWalkActivation(battle, ba.stackNumber, startingPosition, requestedStationary, voluntaryMovementAction);
	}
	return true;
}
