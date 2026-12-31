/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StanceForecast.h"
#include "AttackForecast.h"
#include "HeroActions.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/HeroCommandRules.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/entities/hero/HeroAttributeScale.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"

namespace horizonsCombat
{
namespace
{
/// The present round and the five after it.
constexpr int ROUNDS = 6;
/// Who walks changes from round to round; from this one on the forecast keeps the same picture.
constexpr int SETTLED_ROUND = 2;

/// A melee attack that this stack can make now, around whatever is in the way.
bool reachesAnEnemy(const OrderQuestion & question, const StackOutlook & stack)
{
	if(!stack.unit->isMeleeAttacker())
		return false;
	const auto reach = question.battle.getReachability(stack.unit);
	const auto landings = question.battle.battleGetAvailableHexes(reach, stack.unit, false);
	return std::ranges::any_of(question.outlook.stacks(), [&](const StackOutlook & enemy)
	{
		if(enemy.mine == stack.mine || !question.battle.battleCanAttackUnitAction(stack.unit, enemy.unit))
			return false;
		BattleHex landing;
		reach.distToNearestNeighbour(stack.unit, enemy.unit, &landing);
		return landing.isAvailable() && landings.contains(landing)
			&& question.battle.isMeleeAttackPossibleWithLongReach(stack.unit, enemy.unit, landing);
	});
}

/// It has to be able to come; an army that outshoots ours has no reason to, so its walkers come half as often.
double meleeChance(const OrderQuestion & question, const StackOutlook & enemy, bool outshoots)
{
	constexpr double STAYS_BACK = 0.5;
	if(enemy.mine || enemy.shoots || !enemy.prey || enemy.approach != 0 || enemy.output <= 0 || !enemy.unit->willMove())
		return 0;
	if(enemy.distance <= 1)
		return 1.0;
	if(!reachesAnEnemy(question, enemy))
		return 0;
	return outshoots ? STAYS_BACK : 1.0;
}

/// Whether the stack leaves its hex in that round.
bool walks(const OrderQuestion & question, const StackOutlook & stack, int ahead)
{
	if(ahead > 0)
		return !stack.shoots && stack.approach >= ahead;
	if(stack.unit != &question.actor)
		return !stack.shoots && stack.distance > 1 && stack.unit->willMove();
	if(question.stackAction.actionType == EActionType::WALK)
		return true;
	return question.stackAction.actionType == EActionType::WALK_AND_ATTACK && !question.stackAction.target.empty()
		&& question.stackAction.target.front().hexValue != stack.unit->getPosition();
}

/// What the enemy hero's best damage spell takes from us in a round, if the hero still acts and can pay
/// for it. A hero of the sword casts in half of the rounds.
double expectedHeroSpell(const OrderQuestion & question, bool thisRound)
{
	const auto enemySide = CBattleInfoEssentials::otherSide(question.side);
	const auto * enemy = question.battle.battleGetFightingHero(enemySide);
	if(!enemy || !enemy->hasSpellbook() || (thisRound && question.battle.battleCastSpells(enemySide) > 0))
		return 0;
	double best = 0;
	for(const auto & id : enemy->getSpellsInSpellbook())
	{
		const auto * spell = id.toSpell();
		if(!spell || !spell->isCombat() || !spell->isDamage() || enemy->getSpellCost(spell) > enemy->getManaAvailable())
			continue;
		const auto damage = spell->calculateDamage(enemy);
		for(const auto & stack : question.outlook.stacks())
			if(stack.mine)
				best = std::max(best, healthValue(*stack.unit, std::min(damage, stack.unit->getAvailableHealth())));
	}
	const auto rating = [enemy](PrimarySkill skill) { return heroAttributes::rating(*enemy, skill); };
	const bool ofTheSword = rating(PrimarySkill::ATTACK) + rating(PrimarySkill::DEFENSE)
		> rating(PrimarySkill::SPELL_POWER) + rating(PrimarySkill::KNOWLEDGE);
	return ofTheSword ? best / 2 : best;
}

/// The stance's record of that round, for the stacks that will stand where the round finds them.
HeroOrderState recordOf(const OrderQuestion & question, HeroCommand stance, int ahead)
{
	std::optional<HeroOrderState> record;
	if(ahead == 0)
		record = question.battle.battleGetStance(question.side) == stance
			? question.battle.battleGetHeroOrderState(question.side, stance)
			: question.battle.battlePrepareHeroOrderState(question.side, stance, {});
	// What strengthens a stance at the moment of the choice ends with that round.
	auto result = record ? *record : question.battle.battleStandingStance(question.side, stance);
	std::erase_if(result.anchors, [&](const HeroOrderAnchor & anchor)
	{
		const auto * stack = question.outlook.of(question.battle.battleGetUnitByID(anchor.unitId));
		return stack && walks(question, *stack, ahead);
	});
	return result;
}

/// What a hero spell does to an army in this stance.
double spellShare(const OrderQuestion & question, const HeroOrderState & record)
{
	const auto & rules = question.battle.getBattle()->getHeroCommandRules();
	if(record.command == HeroCommand::VOLLEY)
		return 1.0 + heroCommands::pricePercent(rules, record.command) / 100.0;
	if(record.command == HeroCommand::SPREAD_OUT)
		return 1.0 - question.battle.battleHeroCommandPercent(question.battle.battleGetMyHero(), record, HeroOrderState::INVALID_UNIT_ID) / 100.0;
	return 1.0;
}

/// What our army does to the enemy less what it suffers over the stance's life. Only differences between
/// two stances mean anything. NONE is an army without a stance. `heroSpells` holds the enemy hero's spell
/// of this round and of a later one.
double overItsLife(const OrderQuestion & question, HeroCommand stance, const std::array<double, 2> & heroSpells)
{
	struct Blow
	{
		const StackOutlook * striker;
		double worth;
	};
	double total = 0;
	double chance = 1.0;
	double spell = 0;
	std::vector<Blow> blows;
	std::vector<HeroOrderAnchor> anchors;
	for(int ahead = 0; ahead < ROUNDS; ++ahead, chance *= question.outlook.persistence())
	{
		if(ahead <= SETTLED_ROUND)
		{
			spell = heroSpells[ahead == 0 ? 0 : 1];
			std::vector<HeroOrderState> orders;
			// The records of two later rounds differ only in who still stands on its hex.
			bool sameAsBefore = ahead > 1;
			if(stance != HeroCommand::NONE)
			{
				auto record = recordOf(question, stance, ahead);
				spell *= spellShare(question, record);
				sameAsBefore = sameAsBefore && record.anchors == anchors;
				anchors = record.anchors;
				orders = ahead == 0 ? ordersWith(question.battle, question.side, std::move(record)) : std::vector{std::move(record)};
			}
			if(!sameAsBefore)
			{
				const OrdersView view(question.battle, question.side, std::move(orders));
				blows.clear();
				for(const auto & stack : question.outlook.stacks())
					if(stack.prey && stack.output > 0)
						blows.push_back({&stack, (stack.mine ? 1.0 : -1.0)
							* (harm(question, view, stack) - expectedAnswer(question, view, stack))});
			}
		}
		double round = -spell;
		for(const auto & blow : blows)
			round += question.attackChance(*blow.striker, ahead) * blow.worth;
		total += chance * round;
	}
	return total;
}
}

OrderQuestion::OrderQuestion(const CPlayerBattleCallback & battle, const CStack & actor, const RoundOutlook & outlook,
	const BattleAction & stackAction)
	: battle(battle), actor(actor), outlook(outlook), stackAction(stackAction), side(battle.battleGetMySide())
{
	double shots[2] = {};
	for(const auto & stack : outlook.stacks())
		if(stack.shoots)
			shots[stack.mine] += stack.output;
	for(const auto & stack : outlook.stacks())
		meleeChances.push_back(meleeChance(*this, stack, shots[false] > shots[true]));
}

bool OrderQuestion::attacks(const StackOutlook & stack, int ahead) const
{
	if(!stack.prey)
		return false;
	if(ahead > 0)
		return stack.shoots || stack.approach <= ahead;
	if(stack.unit == &actor)
		return stackAction.actionType == EActionType::WALK_AND_ATTACK || stackAction.actionType == EActionType::SHOOT;
	return stack.approach == 0 && stack.unit->willMove();
}

double OrderQuestion::attackChance(const StackOutlook & stack, int ahead) const
{
	if(ahead == 0 && !stack.mine && !stack.shoots)
		return meleeChances.at(static_cast<size_t>(&stack - outlook.stacks().data()));
	return attacks(stack, ahead) ? 1.0 : 0.0;
}

OrdersView::OrdersView(const CBattleInfoCallback & source, BattleSide side, std::vector<HeroOrderState> orders)
	: source(source), changedSide(side), orders(std::make_shared<const std::vector<HeroOrderState>>(std::move(orders)))
{
}

const IBattleInfo * OrdersView::getBattle() const
{
	return source.getBattle();
}

std::optional<PlayerColor> OrdersView::getPlayerID() const
{
	return source.getPlayerID();
}

VisibleHeroPolicy OrdersView::battleGetVisibleHeroPolicy(BattleSide side) const
{
	return source.battleGetVisibleHeroPolicy(side);
}

std::shared_ptr<const std::vector<HeroOrderState>> OrdersView::preparedHeroOrderStates(BattleSide side) const
{
	return side == changedSide ? orders : source.preparedHeroOrderStates(side);
}

std::vector<HeroOrderState> OrdersView::battleGetHeroOrderStates(BattleSide side) const
{
	return side == changedSide ? *orders : source.battleGetHeroOrderStates(side);
}

std::optional<HeroOrderState> OrdersView::battleGetHeroOrderState(BattleSide side, HeroCommand command) const
{
	if(side != changedSide)
		return source.battleGetHeroOrderState(side, command);
	const auto found = std::ranges::find(*orders, command, &HeroOrderState::command);
	return found == orders->end() ? std::nullopt : std::optional(*found);
}

std::optional<HeroOrderState> OrdersView::battleGetHeroOrderState(BattleSide side) const
{
	if(side != changedSide)
		return source.battleGetHeroOrderState(side);
	return orders->empty() ? std::nullopt : std::optional(orders->back());
}

std::vector<HeroOrderState> ordersWith(const CPlayerBattleCallback & battle, BattleSide side, HeroOrderState record)
{
	auto result = battle.battleGetHeroOrderStates(side);
	const bool stance = heroCommands::isStance(record.command);
	std::erase_if(result, [&](const HeroOrderState & order)
	{
		return stance ? heroCommands::isStance(order.command) : order.command == record.command;
	});
	result.push_back(std::move(record));
	return result;
}

double harm(const OrderQuestion & question, const CBattleInfoCallback & view, const StackOutlook & striker)
{
	if(!striker.prey)
		return 0;
	const auto hit = view.battleEstimateDamage(BattleAttackInfo(striker.unit, striker.prey, 0, striker.shoots));
	const double damage = std::midpoint(static_cast<double>(hit.damage.min), static_cast<double>(hit.damage.max))
		* horizonsBattleForecast::strikeCount(question.battle, *striker.unit, striker.shoots);
	return healthValue(*striker.prey, std::min(damage, static_cast<double>(striker.prey->getAvailableHealth())));
}

double expectedAnswer(const OrderQuestion & question, const CBattleInfoCallback & view, const StackOutlook & striker)
{
	if(striker.shoots || !striker.prey || !striker.prey->ableToRetaliate() || striker.unit->hasBonusOfType(BonusType::BLOCKS_RETALIATION))
		return 0;
	BattleAttackInfo answer(striker.prey, striker.unit, 0, false);
	answer.retaliation = true;
	const auto hit = view.battleEstimateDamage(answer);
	const double damage = std::midpoint(static_cast<double>(hit.damage.min), static_cast<double>(hit.damage.max));
	const double left = 1.0 - std::min(1.0, striker.outputHitPoints / std::max(1.0, static_cast<double>(striker.prey->getAvailableHealth())));
	return left * healthValue(*striker.unit, std::min(damage, static_cast<double>(striker.unit->getAvailableHealth())));
}

std::vector<std::pair<HeroCommand, double>> stanceForecasts(const OrderQuestion & question)
{
	std::vector<std::pair<HeroCommand, double>> result;
	for(const auto stance : heroCommands::STANCES)
		if(question.battle.battleCanUseHeroCommand(question.side, stance))
			result.emplace_back(stance, 0.0);
	if(result.empty())
		return result;
	const std::array heroSpells{expectedHeroSpell(question, true), expectedHeroSpell(question, false)};
	const double present = overItsLife(question, question.battle.battleGetStance(question.side), heroSpells);
	for(auto & [stance, worth] : result)
		worth = overItsLife(question, stance, heroSpells) - present;
	return result;
}
}
