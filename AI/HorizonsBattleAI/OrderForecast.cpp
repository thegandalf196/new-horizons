/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "OrderForecast.h"
#include "HeroActions.h"
#include "RoundOutlook.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace horizonsCombat
{
namespace
{
/// Charge! and Brace! both start at three hexes of travel.
constexpr int LONG_APPROACH = 3;

struct OrderQuestion
{
	const CPlayerBattleCallback & battle;
	const CStack & actor;
	const RoundOutlook & outlook;
	const BattleAction & stackAction;
	BattleSide side;
	const CGHeroInstance & hero;

	/// The Order's own coefficient for this hero, as a fraction.
	double effect(HeroCommand command, const std::string & name) const
	{
		const auto & rules = battle.getBattle()->getHeroCommandRules()["commands"][heroCommands::key(command)]["effects"][name];
		return rules.isNull() ? 0.0 : heroCommands::coefficient(rules, hero) / 100.0;
	}
	bool acts(const StackOutlook & stack) const
	{
		return stack.unit == &actor || stack.unit->willMove();
	}
	/// Attacks hand to hand before the round is over.
	bool strikesThisRound(const StackOutlook & stack) const
	{
		if(stack.unit == &actor)
			return stackAction.actionType == EActionType::WALK_AND_ATTACK;
		return stack.prey && !stack.shoots && stack.approach == 0 && acts(stack);
	}
};

/// The walk to the enemy, around whatever is in the way.
bool chargesFar(const OrderQuestion & question, const StackOutlook & stack)
{
	if(!question.strikesThisRound(stack))
		return false;
	const auto reach = question.battle.getReachability(stack.unit);
	if(stack.unit == &question.actor)
	{
		if(question.stackAction.target.empty())
			return false;
		const auto landing = question.stackAction.target.front().hexValue;
		if(!landing.isAvailable() || landing == stack.unit->getPosition())
			return false;
		const auto steps = reach.distances[landing.toInt()];
		return steps >= LONG_APPROACH && steps < ReachabilityInfo::INFINITE_DIST;
	}
	if(!stack.unit->isMeleeAttacker())
		return false;
	const auto landings = question.battle.battleGetAvailableHexes(reach, stack.unit, false);
	return std::ranges::any_of(question.outlook.stacks(), [&](const StackOutlook & enemy)
	{
		if(enemy.mine || BattleHex::getDistance(stack.unit->getPosition(), enemy.unit->getPosition()) <= LONG_APPROACH
			|| !question.battle.battleCanAttackUnitAction(stack.unit, enemy.unit))
			return false;
		BattleHex landing;
		const auto steps = reach.distToNearestNeighbour(stack.unit, enemy.unit, &landing);
		return steps >= LONG_APPROACH && landing.isAvailable() && landings.contains(landing)
			&& question.battle.isMeleeAttackPossibleWithLongReach(stack.unit, enemy.unit, landing);
	});
}

double charge(const OrderQuestion & question)
{
	double total = 0;
	for(const auto & stack : question.outlook.stacks())
		if(stack.mine && chargesFar(question, stack))
			total += stack.output;
	return total * question.effect(HeroCommand::CHARGE, "meleeDamagePercent");
}

/// Protects whoever keeps its hex: those that have acted, shooters, and those that wait for the enemy.
double holdTheLine(const OrderQuestion & question)
{
	double total = 0;
	for(const auto & stack : question.outlook.stacks())
	{
		if(!stack.mine)
			continue;
		const bool walks = stack.unit == &question.actor ? question.stackAction.actionType == EActionType::WALK
			|| question.stackAction.actionType == EActionType::WALK_AND_ATTACK : !stack.shoots && stack.unit->willMove();
		if(!walks)
			total += stack.incoming * question.outlook.roundsUnderAttack(stack, 1);
	}
	return total * question.effect(HeroCommand::HOLD_THE_LINE, "damageReductionPercent");
}

double riposte(const OrderQuestion & question)
{
	double blows = 0;
	double answers = 0;
	for(const auto & stack : question.outlook.stacks())
	{
		if(stack.mine)
			blows += (stack.incoming - stack.incomingShot) * question.outlook.roundsUnderAttack(stack, 1);
		else if(question.strikesThisRound(stack))
			if(const auto * victim = question.outlook.of(stack.prey); victim && victim->unit->ableToRetaliate())
				answers += victim->output;
	}
	return blows * question.effect(HeroCommand::RIPOSTE, "meleeDamageReductionPercent")
		+ answers * question.effect(HeroCommand::RIPOSTE, "retaliationDamagePercent");
}

/// Our stacks strike first at the enemies that come from afar.
double brace(const OrderQuestion & question)
{
	double total = 0;
	for(const auto & stack : question.outlook.stacks())
		if(!stack.mine && stack.distance > LONG_APPROACH && question.strikesThisRound(stack))
			if(const auto * victim = question.outlook.of(stack.prey))
				total += victim->shoots ? 0.5 * victim->output : victim->output;
	return total * question.effect(HeroCommand::BRACE, "preemptiveDamagePercent");
}

/// Softens the answers to our own attacks.
double feint(const OrderQuestion & question)
{
	const auto order = question.battle.battlePrepareHeroOrderState(question.side, HeroCommand::FEINT, {});
	if(!order || !order->revision)
		return 0;
	double answers = 0;
	for(const auto & stack : question.outlook.stacks())
	{
		if(!stack.mine || !question.strikesThisRound(stack) || stack.unit->hasBonusOfType(BonusType::BLOCKS_RETALIATION))
			continue;
		const auto * enemy = question.outlook.of(stack.prey);
		if(!enemy || !enemy->unit->ableToRetaliate())
			continue;
		const double left = 1.0 - std::min(1.0, stack.outputHitPoints / std::max<double>(1.0, static_cast<double>(enemy->unit->getAvailableHealth())));
		answers += left * healthValue(*stack.unit, std::min(enemy->outputHitPoints, static_cast<double>(stack.unit->getAvailableHealth())))
			* (enemy->shoots ? 0.5 : 1.0);
	}
	return answers * order->revision->feintReductionPercent / 100.0;
}

/// Attack, Defense and Initiative for the living while the Order lasts.
double vanguard(const OrderQuestion & question)
{
	constexpr double DAMAGE_PER_POINT = 0.05;
	constexpr double WORTH_OF_HASTE = 0.2;
	const auto order = question.battle.battlePrepareHeroOrderState(question.side, HeroCommand::VANGUARD, {});
	if(!order || !order->revision)
		return 0;
	const double points = order->revision->vanguardStatBonus * DAMAGE_PER_POINT;
	const int rounds = std::max(1, order->revision->expiresAfterRound - order->issuedRound + 1);
	const double haste = WORTH_OF_HASTE * order->revision->vanguardInitiativePercent / 100.0;
	double total = 0;
	for(const auto & stack : question.outlook.stacks())
		if(stack.mine && order->revision->contains(stack.unit->unitId()))
			total += (points + haste) * stack.output * question.outlook.attacks(stack, rounds)
				+ points * stack.incoming * question.outlook.roundsUnderAttack(stack, rounds);
	return total;
}

struct SideOrder
{
	HeroCommand command;
	double (*forecast)(const OrderQuestion &);
};

constexpr std::array SIDE_ORDERS{
	SideOrder{HeroCommand::CHARGE, charge},
	SideOrder{HeroCommand::HOLD_THE_LINE, holdTheLine},
	SideOrder{HeroCommand::RIPOSTE, riposte},
	SideOrder{HeroCommand::BRACE, brace},
	SideOrder{HeroCommand::VANGUARD, vanguard},
	SideOrder{HeroCommand::FEINT, feint},
};

/// More damage from every shooter that still fires at the marked enemy this round.
double focusFire(const OrderQuestion & question, const StackOutlook & target)
{
	double hits = 0;
	for(const auto & stack : question.outlook.stacks())
		if(stack.mine && stack.shoots && question.acts(stack) && question.battle.battleCanShoot(stack.unit, target.unit->getPosition()))
			hits += stack.prey == target.unit ? stack.outputHitPoints : 0.6 * stack.outputHitPoints;
	const double gained = hits * question.effect(HeroCommand::FOCUS_FIRE, "rangedDamagePercent");
	return healthValue(*target.unit, std::min(gained, static_cast<double>(target.unit->getAvailableHealth())));
}

double secondWind(const OrderQuestion & question, const StackOutlook & target)
{
	return target.approach == 0 ? target.output * heroCommands::secondWindPercent(question.hero) / 100.0 : 0.0;
}

/// Retired Orders are only offered by battles saved under older rules.
double retired(const OrderQuestion & question, const StackOutlook & target)
{
	return 0.05 * std::min(armyValue(*target.unit), armyValue(question.actor));
}

struct AimedOrder
{
	HeroCommand command;
	double (*forecast)(const OrderQuestion &, const StackOutlook &);
};

constexpr std::array AIMED_ORDERS{
	AimedOrder{HeroCommand::FOCUS_FIRE, focusFire},
	AimedOrder{HeroCommand::SECOND_WIND, secondWind},
	AimedOrder{HeroCommand::FLANK, retired},
};
}

std::vector<std::pair<BattleAction, double>> orderForecasts(const CPlayerBattleCallback & battle, const CStack & actor,
	const RoundOutlook & outlook, const BattleAction & stackAction)
{
	std::vector<std::pair<BattleAction, double>> result;
	const auto * hero = battle.battleGetMyHero();
	if(!hero)
		return result;
	const auto side = battle.battleGetMySide();
	const OrderQuestion question{battle, actor, outlook, stackAction, side, *hero};
	for(const auto & [command, forecast] : SIDE_ORDERS)
		if(battle.battleCanUseHeroCommand(side, command))
			result.emplace_back(BattleAction::makeHeroCommand(side, command), forecast(question));
	for(const auto & [command, forecast] : AIMED_ORDERS)
		for(const auto id : battle.battleGetHeroCommandTargets(side, command))
			if(const auto * target = outlook.of(battle.battleGetUnitByID(id)))
				result.emplace_back(BattleAction::makeTargetedHeroCommand(side, command, id), forecast(question, *target));
	const auto wards = battle.battleGetHeroCommandTargets(side, HeroCommand::PROTECT);
	for(const auto protector : wards)
		for(const auto ward : wards)
			if(const auto * target = protector == ward ? nullptr : outlook.of(battle.battleGetUnitByID(ward)))
				if(battle.battlePrepareHeroOrderState(side, HeroCommand::PROTECT, {protector, ward}))
					result.emplace_back(BattleAction::makePairedHeroCommand(side, HeroCommand::PROTECT, protector, ward), retired(question, *target));
	return result;
}
}
