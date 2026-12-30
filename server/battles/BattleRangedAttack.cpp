/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/battle/NewHorizonsCoordinatedMarks.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "BattleActionProcessor.h"
#include "BattleCartIgnition.h"
#include "BattleEnchantedAttack.h"
#include "BattleRangedFollowup.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/NewHorizonsAttackControllers.h"
#include "../../lib/battle/NewHorizonsMachineSpecialties.h"
#include "../../lib/battle/engagement/Engagement.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/gameState/CGameState.h"
namespace
{
bool hasLegalHostileBallistaShot(const CBattleInfoCallback & battle, const battle::Unit * shooter)
{
	if(!shooter || !shooter->alive() || shooter->isGhost() || !shooter->canMove()
		|| !shooter->isBallista() || shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK)
		|| !battle.battleCanShoot(shooter))
		return false;

	for(const auto * target : battle.battleAliveUnits())
	{
		if(!target || !target->alive() || target->isGhost() || battle.battleMatchOwner(shooter, target, true))
			continue;
		for(const auto & hex : target->getHexes())
			if(hex.isValid() && battle.battleCanShoot(shooter, hex))
				return true;
	}
	return false;
}
}

bool BattleActionProcessor::armorerLastStandEndedActivation(const CStack * stack)
{
	if(!stack)
		return false;
	const auto state = stack->acquireState();
	return state && state->armorerLastStandEndedActivation;
}


bool BattleActionProcessor::performPendingRangedFollowUp(const CBattleInfoCallback & battle, const CStack * stack,
	const CStack * destinationStack, BattleHex destination, BattleSide perfectMomentSide, bool allowPursuitContinuation)
{
	// This is its own player-selected attack action: do not route through the
	// generic multi-attack loop, which would repeat this target automatically.
	breakSanctuary(battle, stack);
	const bool featheredDenial = newHorizonsCoordinatedMarks::deniesRetaliation(battle, BattleAttackInfo(stack, destinationStack, 0, true));
	auto rainOfArrows = beginRainOfArrows(battle, stack, destinationStack);
	RelentlessAssaultActionContext relentlessAssault;
	const auto battleId = battle.getBattle()->getBattleID();
	const auto * nativeOwner = gameHandler->gameState().getBattle(battleId);
	const auto sourceId = stack->unitId();
	const auto targetId = destinationStack->unitId();
	makeAttack(battle, stack, destinationStack,
		{.targetHex = destination, .attackIndex = 1, .first = false, .ranged = true,
			.perfectMomentSide = perfectMomentSide}, nullptr, &relentlessAssault, &rainOfArrows);
	const auto * current = gameHandler->gameState().getBattle(battleId);
	if(!current || current != nativeOwner) return true;
	stack = current->battleGetStackByID(sourceId, false);
	destinationStack = current->battleGetStackByID(targetId, false);
	if(!stack || !destinationStack) return true;
	// The damage callback above observes the earned percentage. Clear only
	// after that accepted attack has completed its shared damage calculation.
	battleRangedFollowup::publish(battle, *gameHandler, stack, 0);
	battleRangedFollowup::log(battle, *gameHandler, stack,
		"%s fires the Master Gunner follow-up shot.");

	BonusList attackerBonusesToRemove = *stack->getAllBonuses(Bonus::untilAfterAttackSequence);
	BonusList defenderBonusesToRemove = *destinationStack->getAllBonuses(Bonus::untilAfterAttackSequence);
	if(!featheredDenial) performOrdinaryRangedRetaliation(battle, destinationStack, stack);
	current = gameHandler->gameState().getBattle(battleId);
	if(!current || current != nativeOwner) return true;
	stack = current->battleGetStackByID(sourceId, false);
	destinationStack = current->battleGetStackByID(targetId, false);
	if(!stack || !destinationStack) return true;
	removeBonuses(battle, stack, attackerBonusesToRemove);
	removeBonuses(battle, destinationStack, defenderBonusesToRemove);
	resolveRainOfArrows(battle, stack, rainOfArrows);
	finalizeOpportunistSequence(battle, stack, stack->getMovementRange(0), allowPursuitContinuation);
	return true;
}

bool BattleActionProcessor::walkVolley(const CBattleInfoCallback & battle, const CStack *& stack, const CStack *& target,
	const VolleyPlan & plan, RelentlessAssaultActionContext * relentlessAssault, RainOfArrowsAction & rainOfArrows,
	const std::function<bool()> & reacquire, const std::function<void()> & beyondOpening)
{
	using battle::engagement::BlowRole;
	// A shot that may aim at an empty hex draws no answer: its shots alone.
	std::vector<battle::engagement::Blow> blows;
	if(target && !plan.area)
		blows = battle::engagement::rangedEngagement(battle, *stack, *target, BattleHex::INVALID, plan.side).blows;
	else
		for(int index = 0; index < std::max(1, plan.shots); ++index)
			blows.push_back({.actor = stack->unitId(), .ranged = true, .index = index});
	const auto & shot = plan.shot;
	const bool firstStrike = plan.firstStrike;
	bool beyond = false;
	for(const auto & blow : blows)
	{
		// Relentless Barrage follows the volley on its own; Counterfire answers inside makeAttack.
		if(blow.barrage)
			break;
		const bool opening = blow.role == BlowRole::PRIMARY && blow.index == 0 && !firstStrike;
		if(!opening && !std::exchange(beyond, true))
			beyondOpening();
		if(blow.role == BlowRole::RANGED_RETALIATION && plan.answered)
			performOrdinaryRangedRetaliation(battle, target, stack);
		else if(blow.role != BlowRole::PRIMARY || (!opening && (blow.index >= plan.shots || !stack->alive() || (!plan.area && !target->alive())
			|| !stack->shots.canUse() || armorerLastStandEndedActivation(stack))))
			continue;
		else
		{
			// When the target strikes first the opening shot is not made, so the first shot made
			// here is the one abilities fire on.
			auto made = shot;
			made.attackIndex = blow.index;
			made.first = blow.index == 0;
			made.perfectMomentSide = blow.index == 0 ? shot.perfectMomentSide : BattleSide::NONE;
			makeAttack(battle, stack, target, made, nullptr, relentlessAssault, &rainOfArrows);
		}
		if(!reacquire())
			return false;
	}
	if(!beyond)
		beyondOpening();
	return true;
}

bool BattleActionProcessor::doShootActionCore(const CBattleInfoCallback & battle, const BattleAction & ba,
	bool allowPursuitContinuation)
{
	const CStack * stack = battle.battleGetStackByID(ba.stackNumber);
	const bool pendingFollowUp = battle.battleHasPendingRangedFollowUp(stack);
	battle::Target target = ba.getTarget(&battle);

	if (!canStackAct(battle, stack))
		return false;
	const auto perfectMomentSide = battle.playerToSide(battle.battleGetOwner(stack));

	if(target.empty())
	{
		gameHandler->complain("Destination required for shot action.");
		return false;
	}

	auto destination = target.at(0).hexValue;

	const CStack * destinationStack = battle.battleGetStackByPos(destination);
	const auto nativeBattleId = battle.getBattle()->getBattleID();
	const auto * nativeBattleOwner = gameHandler->gameState().getBattle(nativeBattleId);
	const auto sourceId = stack->unitId();
	const auto targetId = destinationStack ? std::optional{destinationStack->unitId()} : std::nullopt;
	const auto reacquire = [&]()
	{
		const auto * current = gameHandler->gameState().getBattle(nativeBattleId);
		if(!current || current != nativeBattleOwner) return false;
		stack = current->battleGetStackByID(sourceId, false);
		destinationStack = targetId ? current->battleGetStackByID(*targetId, false) : nullptr;
		return stack && (!targetId || destinationStack);
	};

	if (!battle.battleCanShootAction(stack, destination))
	{
		gameHandler->complain("Cannot shoot!");
		return false;
	}

	const bool emptyTileAreaAttack = battle.battleCanTargetEmptyHex(stack);

	if (!destinationStack && !emptyTileAreaAttack)
	{
		gameHandler->complain("No target to shoot!");
		return false;
	}
	if(pendingFollowUp && (!destinationStack || !destinationStack->alive() || destinationStack->isGhost()
		|| battle.battleMatchActionController(stack, destinationStack, true)))
	{
		gameHandler->complain("Master Gunner follow-up must target a living enemy creature.");
		return false;
	}
	if(pendingFollowUp && !battle.battleCanTakeRangedFollowUp(stack))
	{
		gameHandler->complain("The Master Gunner follow-up is no longer usable.");
		return false;
	}

	if(pendingFollowUp)
		return performPendingRangedFollowUp(battle, stack, destinationStack, destination, perfectMomentSide, allowPursuitContinuation);

	const bool featheredDenial = newHorizonsCoordinatedMarks::deniesRetaliation(battle, BattleAttackInfo(stack, destinationStack, 0, true));
	// A ranged attack, including a valid area shot, is an offensive action.
	breakSanctuary(battle, stack);
	const int enchantedPercent = battleEnchantedAttack::pay(*gameHandler, battle, ba);
	auto rainOfArrows = beginRainOfArrows(battle, stack, destinationStack);
	RelentlessAssaultActionContext relentlessAssault;

	int64_t sequenceKills = 0;
	bool equipmentPoisonSpent = false;
	bool firstStrike = false;
	if(!emptyTileAreaAttack)
	{
		static const auto firstStrikeSelector = Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeAll).Or(Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeRanged));
		firstStrike = destinationStack->hasBonus(firstStrikeSelector) && !destinationStack->hasBonusOfType(BonusType::NOT_ACTIVE) && !featheredDenial;
	}

	// Bonuses lasting until after the attack sequence are gathered after the opening shot, so that
	// those it adds (like Blind) are not removed.
	BonusList attackerBonusesToRemove;
	BonusList defenderBonusesToRemove;
	const auto gather = [&]()
	{
		attackerBonusesToRemove = *stack->getAllBonuses(Bonus::untilAfterAttackSequence);
		if(destinationStack)
			defenderBonusesToRemove = *destinationStack->getAllBonuses(Bonus::untilAfterAttackSequence);
	};
	const int totalRangedAttacks = battle::engagement::blowCount(battle, *stack, ba.side, true);
	const VolleyPlan plan{{.targetHex = destination, .first = true, .ranged = true, .perfectMomentSide = perfectMomentSide,
		.equipmentPoisonSpent = &equipmentPoisonSpent, .enchantedDamagePercent = enchantedPercent, .hostileCreatureKills = &sequenceKills},
		totalRangedAttacks, ba.side, firstStrike, !featheredDenial && !emptyTileAreaAttack, emptyTileAreaAttack};
	if(!walkVolley(battle, stack, destinationStack, plan, &relentlessAssault, rainOfArrows, reacquire, gather))
		return true;

	if(destinationStack && sequenceKills > 0)
		performRelentlessBarrage(battle, stack, destinationStack, destination, totalRangedAttacks, relentlessAssault, rainOfArrows);
	if(!reacquire()) return true;
	if(destinationStack && destinationStack->alive() && !destinationStack->isGhost())
	{
		newHorizonsCartEffects::resolveForceArrow(*gameHandler, *owner, battle, stack, destinationStack);
		if(!reacquire()) return true;
	}

	removeBonuses(battle, stack, attackerBonusesToRemove);
	removeBonuses(battle, destinationStack, defenderBonusesToRemove);
	resolveRainOfArrows(battle, stack, rainOfArrows);

	const auto * masterGunnerHero = battle.battleGetOwnerHero(stack);
	const auto state = stack->acquireState();
	if(destinationStack && stack->alive() && !stack->isGhost()
		&& !armorerLastStandEndedActivation(stack)
		&& !battle.battleMatchOwner(stack, destinationStack, true)
		&& stack->isBallista() && !stack->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK)
		&& state && state->rangedFollowUpDamagePercent == 0
		&& masterGunnerHero && masterGunnerHero->hasActivePerk(
			"new-horizons:warMachines", "new-horizons:warMachines.masterGunner")
		&& hasLegalHostileBallistaShot(battle, stack))
	{
		battleRangedFollowup::grant(battle, *gameHandler, stack, masterGunnerHero, newHorizonsMachineSpecialties::MASTER_GUNNER_ORDINARY_FOLLOW_UP_DAMAGE_PERCENT);
	}
	if(!allowPursuitContinuation || !battle.battleHasPendingRangedFollowUp(stack))
		finalizeOpportunistSequence(battle, stack, stack->getMovementRange(0), allowPursuitContinuation);

	return true;
}

