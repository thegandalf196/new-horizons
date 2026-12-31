/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroStance.h"
#include "BattleInfo.h"
#include "HeroOrderEffects.h"
#include "NewHorizonsCommandResources.h"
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

void captureLastingModifiers(HeroOrderState & order, const CGHeroInstance & hero, int heroMorale)
{
	order.heroicSpiritEfficiencyBonusPercent = newHorizonsCommand::heroicSpiritEfficiency(&hero, heroMorale);
	const auto passive = newHorizonsPassiveDivineMandate::capturePolicy(&hero);
	if(passive.rank != 0)
		order.passiveDivineMandate = passive;
}

uint16_t holdMagicResistance(const JsonNode & rules, const CGHeroInstance & hero, int efficiency)
{
	if(!hero.hasActivePerk(newHorizonsIronDiscipline::SKILL, newHorizonsIronDiscipline::PERK))
		return 0;
	const int physicalReduction = std::clamp(heroCommands::coefficient(
		heroCommands::percentFormula(rules, HeroCommand::HOLD_THE_LINE), hero, efficiency), 0, 100);
	return static_cast<uint16_t>(physicalReduction * newHorizonsIronDiscipline::BASIS_POINTS_PER_PHYSICAL_PERCENT);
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

namespace heroCommands
{
int finalCap(const JsonNode & rules, const CGHeroInstance & hero, HeroCommand command)
{
	return percentCap(rules, command) + addedPercent(rules, hero, command);
}

int finalPercent(const JsonNode & rules, const CGHeroInstance & hero, HeroCommand command, int own, int warcastPercent)
{
	const int cap = finalCap(rules, hero, command);
	const int percent = std::clamp(newHorizonsWarcast::scaled(own + addedPercent(rules, hero, command), warcastPercent), 0, cap);
	return command == HeroCommand::STAND_READY ? newHorizonsCombatSkills::standReadyPercent(percent, cap, &hero) : percent;
}

std::optional<CommandValues> standingStanceValues(const JsonNode & rules, const CGHeroInstance & hero, HeroCommand stance)
{
	if(!isStance(stance) || !supportedByRules(rules, stance))
		return {};
	HeroOrderState order;
	order.command = stance;
	heroStance::captureLastingModifiers(order, hero, hero.moraleVal());
	CommandValues result;
	result.percent = finalPercent(rules, hero, stance,
		coefficient(percentFormula(rules, stance), hero, order.divineMandateEfficiencyBonusPercent()));
	result.cap = finalCap(rules, hero, stance);
	result.pricePercent = pricePercent(rules, stance);
	if(stance == HeroCommand::HOLD_THE_LINE)
		result.magicResistanceBasisPoints = heroStance::holdMagicResistance(rules, hero, order.divineMandateEfficiencyBonusPercent());
	return result;
}

double stanceStrength(const JsonNode & rules, const CGHeroInstance & hero)
{
	// An army that deals d times the damage and takes 1/t of it is as good as one sqrt(d * t) times as large.
	double best = 1.0;
	if(const auto press = standingStanceValues(rules, hero, HeroCommand::PRESS_THE_ATTACK))
		best = std::max(best, (1.0 + press->percent / 100.0) / (1.0 + press->pricePercent / 100.0));
	if(const auto hold = standingStanceValues(rules, hero, HeroCommand::HOLD_THE_LINE))
		best = std::max(best, (1.0 - hold->pricePercent / 100.0) / (1.0 - std::min(90, hold->percent) / 100.0));
	return std::sqrt(best);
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
	const int own = heroOrderCoefficient(heroCommands::percentFormula(rules, order.command), hero, &order, recipient);
	return heroCommands::finalPercent(rules, *hero, order.command, own, order.warcastPercentFor(recipient));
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
	const auto * stack = command == HeroCommand::STAND_READY ? battleGetUnitByID(target) : nullptr;
	if(stack && !heroCommands::canStrikeFirst(*stack))
		result.percent = 0;
	result.cap = heroCommands::finalCap(rules, *hero, command);
	result.pricePercent = heroCommands::pricePercent(rules, command);
	result.magicResistanceBasisPoints = order->holdMagicalReductionFor(target);
	return result;
}

int64_t CBattleInfoCallback::battleHeroSpellDamageAfterStance(const battle::Unit * target, int64_t damage) const
{
	if(damage <= 0 || !target)
		return damage;
	const auto side = playerToSide(battleGetOwner(target));
	const auto stance = battleGetStance(side);
	if(stance != HeroCommand::SPREAD_OUT && stance != HeroCommand::VOLLEY)
		return damage;
	const auto order = battleGetHeroOrderState(side, stance);
	if(!order || !order->scheduledFor(target->unitId(), battleGetRound())
		|| battleOwnOrderUnitRejection(side, target) != heroCommands::TargetRejection::NONE)
		return damage;
	const int percent = stance == HeroCommand::SPREAD_OUT
		? 100 - battleHeroCommandPercent(battleGetOwnerHero(target), *order, target->unitId())
		: 100 + heroCommands::pricePercent(getBattle()->getHeroCommandRules(), stance);
	return damage / 100 * percent + damage % 100 * percent / 100;
}
