/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroStance.h"
#include "BattleInfo.h"
#include "HeroOrderEffects.h"
#include "NewHorizonsCombatSkills.h"
#include "NewHorizonsWarcast.h"
#include "../mapObjects/CGHeroInstance.h"

namespace heroStance
{
void dropRecord(SideInBattle & side)
{
	std::erase_if(side.orderStates, [](const HeroOrderState & order) { return heroCommands::isStance(order.command); });
	side.activeOrder = side.orderStates.empty() ? HeroCommand::NONE : side.orderStates.back().command;
}

void validate(const SideInBattle & side, bool commandsEnabled)
{
	if(side.stance != HeroCommand::NONE && (!commandsEnabled || !heroCommands::isStance(side.stance)))
		throw std::runtime_error("Invalid saved battle stance");
	for(const auto & order : side.orderStates)
		if(heroCommands::isStance(order.command) && order.command != side.stance)
			throw std::runtime_error("A battle side has the record of a stance that is not in force");
}
}

HeroCommand BattleInfo::getStance(BattleSide side) const
{
	return side == BattleSide::ATTACKER || side == BattleSide::DEFENDER ? sides.at(side).stance : HeroCommand::NONE;
}

void BattleInfo::setOpeningStance(BattleSide side, HeroCommand stance)
{
	if(round != 0 || (stance != HeroCommand::NONE && (!heroCommands::isStance(stance) || !heroCommands::enabled(heroCommandRules))))
		throw std::runtime_error("Invalid opening stance");
	sides.at(side).stance = stance;
}

void BattleInfo::renewStances()
{
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto stance = sides.at(side).stance;
		if(stance == HeroCommand::NONE || !getSideHero(side))
			continue;
		const auto record = battleStandingStance(side, stance);
		setHeroOrderState(side, record);
		heroCommands::applyIssuedOrderGrants(*this, heroCommands::prepareIssuedOrderGrants(*this, side, record));
	}
}

HeroCommand CBattleInfoCallback::battleGetStance(BattleSide side) const
{
	return getBattle() && (side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
		? getBattle()->getStance(side) : HeroCommand::NONE;
}

std::vector<HeroOrderAnchor> CBattleInfoCallback::battleStancePositions(BattleSide side) const
{
	std::vector<HeroOrderAnchor> result;
	for(const auto * unit : battleAliveUnits())
		if(battleOwnOrderUnitRejection(side, unit) == heroCommands::TargetRejection::NONE)
			result.push_back({unit->unitId(), unit->getPosition().toInt()});
	return result;
}

HeroOrderState CBattleInfoCallback::battleStandingStance(BattleSide side, HeroCommand stance) const
{
	HeroOrderState result;
	result.command = stance;
	result.issuedRound = battleGetRound();
	battleCaptureHeroOrderModifiers(side, result, false);
	if(heroCommands::needsUnmovedStack(stance))
		result.anchors = battleStancePositions(side);
	return result;
}

int CBattleInfoCallback::battleHeroCommandPercent(const CGHeroInstance * hero, const HeroOrderState & order,
	uint32_t recipient) const
{
	if(!hero || !getBattle() || !heroCommands::supportedByRules(getBattle()->getHeroCommandRules(), order.command))
		return 0;
	const auto & rules = getBattle()->getHeroCommandRules();
	const int added = heroCommands::addedPercent(rules, *hero, order.command);
	const int own = heroOrderCoefficient(heroCommands::percentFormula(rules, order.command), hero, &order, recipient);
	const int percent = std::clamp(newHorizonsWarcast::scaled(own + added, order.warcastPercentFor(recipient)),
		0, heroCommands::percentCap(rules, order.command) + added);
	return order.command == HeroCommand::STAND_READY ? newHorizonsCombatSkills::bracePreemptivePercent(percent, hero) : percent;
}

std::optional<heroCommands::CommandValues> CBattleInfoCallback::battleGetCommandValues(BattleSide side,
	HeroCommand command, uint32_t target) const
{
	const auto * hero = battleGetFightingHero(side);
	if(!hero || !getBattle() || !heroCommands::supportedByRules(getBattle()->getHeroCommandRules(), command))
		return {};
	const bool targeted = heroCommands::needsTarget(command);
	auto order = battleGetHeroOrderState(side, command);
	if(order && (!order->hasScheduledRecipients(battleGetRound())
		|| (targeted && target != HeroOrderState::INVALID_UNIT_ID && order->primaryTargetUnitId != target)))
		order.reset();
	if(!order && (!targeted || target != HeroOrderState::INVALID_UNIT_ID))
		order = battlePrepareHeroOrderState(side, command, targeted ? std::vector<uint32_t>{target} : std::vector<uint32_t>{});
	if(!order)
	{
		order.emplace();
		order->command = command;
		order->issuedRound = battleGetRound();
		battleCaptureHeroOrderModifiers(side, *order, true);
	}
	const auto & rules = getBattle()->getHeroCommandRules();
	heroCommands::CommandValues result;
	result.percent = battleHeroCommandPercent(hero, *order,
		command == HeroCommand::FOCUS_FIRE ? HeroOrderState::INVALID_UNIT_ID : target);
	result.cap = heroCommands::percentCap(rules, command) + heroCommands::addedPercent(rules, *hero, command);
	result.pricePercent = heroCommands::pricePercent(rules, command);
	return result;
}
