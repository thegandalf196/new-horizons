/*
 * DamageOrderPayload.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "NewHorizonsCommandResources.h"
#include "CBattleInfoCallback.h"
#include "DamagePayloadPreparation.h"
#include "IBattleState.h"
#include "CUnitState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "PassiveDivineMandate.h"
#include "NewHorizonsWarcast.h"
#include "resistance/DamageClassification.h"
#include "resistance/ResistanceAttackPreparation.h"

namespace
{
constexpr int SHOCK_ASSAULT_DEFENSE_IGNORE_PERCENT = 25;

bool eligibleDamageOrderUnit(const battle::Unit * unit)
{
	return unit && unit->alive() && !unit->isGhost() && !unit->isTurret()
		&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& unit->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER;
}

/// What a stance or an Order multiplies the blow by, after every other modifier.
void multiplyDamage(DamagePayloadPreparation & p, int percent)
{
	p.payload.heroOrderFinalDamageMultipliers.push_back(percent);
	if(p.payload.heroOrderFinalDamageMultiplier == 100)
		p.payload.heroOrderFinalDamageMultiplier = percent;
}
}

void CBattleInfoCallback::prepareDamageOrders(const BattleAttackInfo & info,
	DamagePayloadPreparation & p) const
{
	// The calculator sees only the payload, so the attack's kind travels with it.
	p.payload.damageKind = battle::damageKind(info);
	if(newHorizonsCommand::unbrokenRanks(*this, info.defender))
		p.payload.commandBeneficiaryDamageMultiplierPercent = 80;
	if(heroCommands::isCanonicalRules(getBattle()->getHeroCommandRules())
		&& info.attacker && info.defender && !info.attacker->isGhost() && !info.defender->isGhost())
	{
		const auto attack = p.readAttackerHero(*this, info);
		const auto defend = p.readDefenderHero(*this, info);
		const auto attackerSide = playerToSide(p.readAttackerOwner(*this, info));
		const auto defenderSide = playerToSide(p.readDefenderOwner(*this, info));
		const auto attackerLease = preparedHeroOrderStates(attackerSide);
		const auto defenderLease = preparedHeroOrderStates(defenderSide);
		// Keep fallback storage distinct: a conditional value expression would
		// copy even the prepared vector on every damage probe.
		std::vector<HeroOrderState> attackerFallback, defenderFallback;
		if(!attackerLease) attackerFallback = battleGetHeroOrderStates(attackerSide);
		if(!defenderLease) defenderFallback = battleGetHeroOrderStates(defenderSide);
		const auto & attackerStates = attackerLease ? *attackerLease : attackerFallback;
		const auto & defenderStates = defenderLease ? *defenderLease : defenderFallback;
		if(p.readAttackerOwner(*this, info) != p.readDefenderOwner(*this, info))
		{
			const auto attackerRiders = newHorizonsPassiveDivineMandate::activeOrderRiders(*this, info.attacker, attackerStates);
			const auto defenderRiders = newHorizonsPassiveDivineMandate::activeOrderRiders(*this, info.defender, defenderStates);
			if(!info.shooting)
			{
				p.payload.heroOrderDamagePercent += attackerRiders.meleeDamagePercent;
				p.payload.meleeDefenseIgnorePercent += attackerRiders.meleeDefenseIgnorePercent;
			}
			if(defenderRiders.enemyAttackReductionPercent != 0)
			{
				p.payload.heroOrderDamageReductionPercent = defenderRiders.enemyAttackReductionPercent;
				if(info.physicalDamage)
					p.payload.heroOrderDamageReductionPercents.push_back(defenderRiders.enemyAttackReductionPercent);
			}
		}
		prepareAttackerDamageOrders(info, p, attack, attackerSide, attackerStates);
		prepareDefenderDamageOrders(info, p, defend, defenderStates);
	}
	resistance::prepareAttackFacts(*this, info, p);
}

void CBattleInfoCallback::prepareAttackerDamageOrders(const BattleAttackInfo & info,
	DamagePayloadPreparation & p, const CGHeroInstance * attack,
	BattleSide attackerSide, const std::vector<HeroOrderState> & attackerStates) const
{
	const auto recordAttackerCause = [&](HeroCommand command)
	{
		p.causes.attackerOrderCauses.push_back(command);
		if(p.causes.attackerOrderCause == HeroCommand::NONE)
			p.causes.attackerOrderCause = command;
	};
	const auto & rules = getBattle()->getHeroCommandRules();
	const bool opponents = p.readAttackerOwner(*this, info) != p.readDefenderOwner(*this, info);
	const bool eligible = eligibleDamageOrderUnit(info.attacker);
	// A strike before the enemy's blow is Stand Ready's own; it is neither an attack nor a retaliation.
	const bool ownAttack = !info.retaliation && !info.bracePreemptive;
	for(const auto & order : attackerStates)
	{
		if(!attack || !eligible || !order.scheduledFor(info.attacker->unitId(), battleGetRound()))
			continue;
		bool applies = false;
		bool multiplies = false;
		switch(order.command)
		{
		case HeroCommand::PRESS_THE_ATTACK:
			applies = ownAttack && !info.shooting;
			if(applies && !info.secondaryAttack && info.chargeDistance >= 3 && info.physicalDamage && opponents
				&& attack->hasActivePerk(newHorizonsHeroes::BuiltinCombatPerk::ShockAssault))
				p.payload.chargeDefenseIgnorePercent = SHOCK_ASSAULT_DEFENSE_IGNORE_PERCENT;
			break;
		case HeroCommand::VOLLEY:
			applies = info.shooting && battleIsHoldTheLineRecipient(order, info.attacker);
			break;
		case HeroCommand::FEINT:
			applies = ownAttack;
			break;
		case HeroCommand::FOCUS_FIRE:
			// The bonus to shots travels as the targeted ranged command.
			applies = !info.shooting && battleIsFocusFireBlow(info.attacker, info.defender, info.secondaryAttack);
			break;
		case HeroCommand::STAND_READY:
			applies = multiplies = info.bracePreemptive && !info.shooting;
			break;
		case HeroCommand::SECOND_WIND:
			applies = multiplies = order.secondWindActive;
			break;
		case HeroCommand::HOLD_THE_LINE:
			multiplyDamage(p, 100 - heroCommands::pricePercent(rules, order.command));
			break;
		default:
			break;
		}
		if(!applies)
			continue;
		const int percent = order.command == HeroCommand::FOCUS_FIRE ? battleFocusFirePercent(attackerSide, info.attacker->unitId())
			: battleHeroCommandPercent(attack, order, info.attacker->unitId());
		if(multiplies)
			multiplyDamage(p, percent);
		else
			p.payload.heroOrderDamagePercent += percent;
		if(percent > 0)
			recordAttackerCause(order.command);
	}
	if(opponents)
		newHorizonsWarcast::addAttackRiders(attackerStates, info.attacker->unitId(), battleGetRound(),
			p.payload.heroOrderDamagePercent, p.payload.arcaneInspirationDefenseIgnorePercent);
}

void CBattleInfoCallback::prepareDefenderDamageOrders(const BattleAttackInfo & info,
	DamagePayloadPreparation & p, const CGHeroInstance * defend,
	const std::vector<HeroOrderState> & defenderStates) const
{
	const auto recordDefenderCause = [&](HeroCommand command)
	{
		p.causes.defenderOrderCauses.push_back(command);
		if(p.causes.defenderOrderCause == HeroCommand::NONE)
			p.causes.defenderOrderCause = command;
	};
	const auto & rules = getBattle()->getHeroCommandRules();
	for(const auto & order : defenderStates)
	{
		if(!defend || !eligibleDamageOrderUnit(info.defender) || !order.scheduledFor(info.defender->unitId(), battleGetRound()))
			continue;
		const int price = heroCommands::pricePercent(rules, order.command);
		switch(order.command)
		{
		case HeroCommand::HOLD_THE_LINE:
			if(info.physicalDamage && battleIsHoldTheLineRecipient(order, info.defender))
			{
				const int percent = battleHeroCommandPercent(defend, order, info.defender->unitId());
				if(percent <= 0)
					break;
				if(p.payload.heroOrderDamageReductionPercent == 0)
					p.payload.heroOrderDamageReductionPercent = percent;
				p.payload.heroOrderDamageReductionPercents.push_back(percent);
				recordDefenderCause(order.command);
			}
			break;
		case HeroCommand::SPREAD_OUT:
			if(info.shooting)
			{
				multiplyDamage(p, 100 - battleHeroCommandPercent(defend, order, info.defender->unitId()));
				recordDefenderCause(order.command);
			}
			else
				multiplyDamage(p, 100 + price);
			break;
		case HeroCommand::PRESS_THE_ATTACK:
			if(info.physicalDamage)
				multiplyDamage(p, 100 + price);
			break;
		case HeroCommand::VOLLEY:
			if(info.shooting)
				multiplyDamage(p, 100 + price);
			break;
		default:
			break;
		}
	}
}
