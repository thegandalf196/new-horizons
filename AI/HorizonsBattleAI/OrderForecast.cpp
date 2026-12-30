/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "OrderForecast.h"
#include "HeroActions.h"
#include "RoundOutlook.h"
#include "StanceForecast.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/HeroCommandRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace horizonsCombat
{
namespace
{
/// The Order's percentage if it is given to (or, for Focus Fire, against) this stack, as a fraction.
double percentOf(const OrderQuestion & question, HeroCommand order, const StackOutlook & target)
{
	const auto values = question.battle.battleGetCommandValues(question.side, order, target.unit->unitId());
	return values ? values->percent / 100.0 : 0.0;
}

/// Focus Fire and Feint share one bracket with the stack's other damage bonuses, so they raise its damage
/// by less than their percentage. Feint for this stack shows by how much, per point of percentage.
double bracketShare(const OrderQuestion & question, const StackOutlook & stack)
{
	HeroOrderState order;
	order.command = HeroCommand::FEINT;
	order.issuedRound = question.battle.battleGetRound();
	order.primaryTargetUnitId = stack.unit->unitId();
	const double percent = question.battle.battleHeroCommandPercent(question.battle.battleGetMyHero(), order, stack.unit->unitId()) / 100.0;
	if(percent <= 0 || !stack.prey)
		return 1.0;
	const auto middle = [&](const CBattleInfoCallback & view)
	{
		const auto hit = view.battleEstimateDamage(BattleAttackInfo(stack.unit, stack.prey, 0, stack.shoots));
		return std::midpoint(static_cast<double>(hit.damage.min), static_cast<double>(hit.damage.max));
	};
	auto without = question.battle.battleGetHeroOrderStates(question.side);
	std::erase_if(without, [](const HeroOrderState & held) { return held.command == HeroCommand::FEINT; });
	auto with = without;
	with.push_back(order);
	const double plain = middle(OrdersView(question.battle, question.side, std::move(without)));
	if(plain <= 0)
		return 1.0;
	return std::clamp((middle(OrdersView(question.battle, question.side, std::move(with))) / plain - 1.0) / percent, 0.0, 1.0);
}

/// The chance that a shooter leaves its best target for the marked one. It does so when the Order makes
/// the marked one the better shot.
double turnsTo(const StackOutlook & shooter, const StackOutlook & target, double raised)
{
	constexpr double OTHERWISE = 0.25;
	return !shooter.prey || shooter.prey == target.unit
		|| healthValue(*target.unit, 1) * (1.0 + raised) >= healthValue(*shooter.prey, 1) ? 1.0 : OTHERWISE;
}

/// More damage from everybody who still attacks the marked enemy this round.
double focusFire(const OrderQuestion & question, const StackOutlook & target)
{
	const double percent = percentOf(question, HeroCommand::FOCUS_FIRE, target);
	double gained = 0;
	for(const auto & stack : question.outlook.stacks())
	{
		if(!stack.mine || !question.attacks(stack))
			continue;
		if(stack.shoots ? !question.battle.battleCanShoot(stack.unit, target.unit->getPosition()) : stack.prey != target.unit)
			continue;
		const double raised = percent * bracketShare(question, stack);
		gained += stack.outputHitPoints * raised * (stack.shoots ? turnsTo(stack, target, raised) : 1.0);
	}
	return healthValue(*target.unit, std::min(gained, static_cast<double>(target.unit->getAvailableHealth())));
}

/// More damage from the one stack, and no answer to it.
double feint(const OrderQuestion & question, const StackOutlook & target)
{
	if(!question.attacks(target))
		return 0;
	return target.output * percentOf(question, HeroCommand::FEINT, target) * bracketShare(question, target)
		+ expectedAnswer(question, question.battle, target);
}

/// The stack strikes everyone who comes to it, and those it hurts strike back with fewer.
double standReady(const OrderQuestion & question, const StackOutlook & target)
{
	const auto order = question.battle.battlePrepareHeroOrderState(question.side, HeroCommand::STAND_READY, {target.unit->unitId()});
	if(!order)
		return 0;
	const OrdersView view(question.battle, question.side, ordersWith(question.battle, question.side, *order));
	double total = 0;
	for(const auto & enemy : question.outlook.stacks())
	{
		if(enemy.mine || enemy.shoots || enemy.prey != target.unit)
			continue;
		const double chance = question.attackChance(enemy);
		if(chance <= 0 || !view.battleStandReadyStrikesFirst(enemy.unit, target.unit))
			continue;
		BattleAttackInfo strike(target.unit, enemy.unit, 0, false);
		strike.bracePreemptive = true;
		const auto hit = view.battleEstimateDamage(strike);
		const auto health = static_cast<double>(enemy.unit->getAvailableHealth());
		const double damage = std::min(health, std::midpoint(static_cast<double>(hit.damage.min), static_cast<double>(hit.damage.max)));
		total += chance * (healthValue(*enemy.unit, damage) + enemy.output * damage / std::max(1.0, health));
	}
	return total;
}

double secondWind(const OrderQuestion & question, const StackOutlook & target)
{
	return target.approach == 0 ? target.output * percentOf(question, HeroCommand::SECOND_WIND, target) : 0.0;
}

struct AimedOrder
{
	HeroCommand command;
	double (*forecast)(const OrderQuestion &, const StackOutlook &);
};

constexpr std::array AIMED_ORDERS{
	AimedOrder{HeroCommand::SECOND_WIND, secondWind},
	AimedOrder{HeroCommand::FOCUS_FIRE, focusFire},
	AimedOrder{HeroCommand::FEINT, feint},
	AimedOrder{HeroCommand::STAND_READY, standReady},
};
}

std::vector<std::pair<BattleAction, double>> orderForecasts(const CPlayerBattleCallback & battle, const CStack & actor,
	const RoundOutlook & outlook, const BattleAction & stackAction)
{
	std::vector<std::pair<BattleAction, double>> result;
	if(!battle.battleGetMyHero())
		return result;
	// The hero has one action a round: these values compete with each other and with the spells.
	const OrderQuestion question(battle, actor, outlook, stackAction);
	for(const auto & [stance, worth] : stanceForecasts(question))
		result.emplace_back(BattleAction::makeHeroCommand(question.side, stance), worth);
	for(const auto & [command, forecast] : AIMED_ORDERS)
		for(const auto id : battle.battleGetHeroCommandTargets(question.side, command))
			if(const auto * target = outlook.of(battle.battleGetUnitByID(id)))
				result.emplace_back(BattleAction::makeTargetedHeroCommand(question.side, command, id), forecast(question, *target));
	return result;
}
}
