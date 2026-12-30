/*
 * HeroCommandPreparation.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "HeroCommandCoefficient.h"
#include "HeroOrderEffects.h"
#include "NewHorizonsCommandResources.h"
#include "NewHorizonsWarfare.h"
#include "IBattleState.h"
#include "CUnitState.h"
#include "NewHorizonsDivineMandate.h"
#include "HeroStance.h"
#include "NewHorizonsIronWill.h"
#include "NewHorizonsSwiftRebirth.h"
#include "NewHorizonsWarcast.h"
#include "NewHorizonsStaffbreaker.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../bonuses/BonusSelector.h"

std::optional<HeroOrderState> CBattleInfoCallback::battleFinalizeHeroOrderState(BattleSide side,
	HeroOrderState result) const
{
	using Reason = heroCommands::TargetRejection;
	const auto command = result.command;
	const auto * hero = battleGetFightingHero(side);
	const auto allowance = battleGetOrderActionAllowance(side);
	const auto & formula = heroCommands::percentFormula(getBattle()->getHeroCommandRules(), command);
	if(allowance && allowance->allowance == HeroActionAllowanceState::AllowanceKind::ORDER
		&& allowance->source == HeroActionAllowanceState::GrantSource::DIVINE_MANDATE
		&& (newHorizonsDivineMandate::hasRoyalStandardPerk(hero)
			|| newHorizonsDivineMandate::hasDivineDisciplinePerk(hero)
			|| newHorizonsDivineMandate::hasCrownAndAltarPerk(hero)))
	{
		for(const auto * unit : battleAliveUnits())
		{
			if(battleOwnOrderUnitRejection(side, unit) != Reason::NONE)
				continue;
			if(result.covers(unit->unitId()))
				result.royalStandardRecipientUnitIds.push_back(unit->unitId());
		}
		std::sort(result.royalStandardRecipientUnitIds.begin(), result.royalStandardRecipientUnitIds.end());
		if(newHorizonsDivineMandate::hasCrownAndAltarPerk(hero))
		{
			const auto & ledger = getBattle()->getHeroActionAllowances(side);
			const auto grant = std::find_if(ledger.grants.begin(), ledger.grants.end(),
				[&allowance](const auto & entry) { return entry.id == allowance->grantId; });
			if(grant != ledger.grants.end())
				std::set_intersection(result.royalStandardRecipientUnitIds.begin(), result.royalStandardRecipientUnitIds.end(),
					grant->divineMandateRecipients.begin(), grant->divineMandateRecipients.end(),
					std::back_inserter(result.crownAndAltarRecipientUnitIds));
			if(!result.crownAndAltarRecipientUnitIds.empty())
			{
				if(command == HeroCommand::FOCUS_FIRE)
					result.crownAndAltarFocusFirePercent = heroCommands::coefficient(
						newHorizonsDivineMandate::crownOrderFormula(formula, true),
						*hero, result.divineMandateEfficiencyBonusPercent());
				if(command == HeroCommand::HOLD_THE_LINE && result.holdMagicalReductionBasisPoints != 0)
					result.crownAndAltarHoldReductionBasisPoints = static_cast<uint16_t>(std::clamp(
						heroCommands::coefficient(newHorizonsDivineMandate::crownOrderFormula(formula, true), *hero,
							result.divineMandateEfficiencyBonusPercent()), 0, 100)
						* newHorizonsIronDiscipline::BASIS_POINTS_PER_PHYSICAL_PERCENT);
			}
		}
		if(command != HeroCommand::SECOND_WIND && !heroCommands::isStance(command)
			&& newHorizonsDivineMandate::hasDivineDisciplinePerk(hero))
			result.divineDisciplineRecipientUnitIds = result.royalStandardRecipientUnitIds;
		if(!newHorizonsDivineMandate::hasRoyalStandardPerk(hero))
			result.royalStandardRecipientUnitIds.clear();
	}
	const auto ironRecipients = newHorizonsIronWill::recipients(*this, side, result);
	if(!ironRecipients.empty())
	{
		result.ironWillLifetime = true;
		result.divineDisciplineRecipientUnitIds = ironRecipients;
	}
	if(newHorizonsWarcast::skillRank(hero) > 0)
		battleCaptureWarcastOrder(side, result);
	result.validateShape();
	return result;
}

void CBattleInfoCallback::battleCaptureHeroOrderModifiers(BattleSide side, HeroOrderState & result, bool chosenNow) const
{
	const auto command = result.command;
	const auto * hero = battleGetFightingHero(side);
	const auto allowance = battleGetOrderActionAllowance(side);
	heroStance::captureLastingModifiers(result, *hero, battleGetHeroMorale(side));
	if(chosenNow)
	{
		if(!heroCommands::isStance(command))
			result.battlePlanEfficiencyBonusPercent = newHorizonsWarfare::battlePlanBonus(*this, side);
		result.staffbreakerEfficiencyBonusPercent = newHorizonsStaffbreaker::orderEfficiencyBonusPercent(*this, side);
	}
	if(chosenNow && allowance && allowance->allowance == HeroActionAllowanceState::AllowanceKind::ORDER
		&& allowance->source == HeroActionAllowanceState::GrantSource::DIVINE_MANDATE)
	{
		result.sacredCommandEfficiencyBonusPercent =
			newHorizonsDivineMandate::sacredCommandEfficiencyBonusPercent(hero);
		result.knightlySequenceEfficiencyBonusPercent =
			newHorizonsDivineMandate::knightlySequenceOrderBonusPercent(hero);
	}
	if(command == HeroCommand::HOLD_THE_LINE
		&& hero->hasActivePerk(newHorizonsIronDiscipline::SKILL, newHorizonsIronDiscipline::PERK))
	{
		const int physicalReduction = std::clamp(heroCommands::coefficient(
			heroCommands::percentFormula(getBattle()->getHeroCommandRules(), command), *hero, result.divineMandateEfficiencyBonusPercent()), 0, 100);
		result.holdMagicalReductionBasisPoints = static_cast<uint16_t>(physicalReduction
			* newHorizonsIronDiscipline::BASIS_POINTS_PER_PHYSICAL_PERCENT);
	}
}

std::optional<HeroOrderState> CBattleInfoCallback::battlePrepareHeroOrderStateImpl(BattleSide side,
	HeroCommand command, const std::vector<uint32_t> & targetUnitIds, heroCommands::TargetRejection & rejection) const
{
	using Reason = heroCommands::TargetRejection;
	rejection = Reason::NONE;
	const auto reject = [&rejection](Reason reason) -> std::optional<HeroOrderState>
	{
		rejection = reason;
		return {};
	};
	if(!getBattle() || !heroCommands::isCanonicalRules(getBattle()->getHeroCommandRules())
		|| !heroCommands::isActive(command) || !battleHeroCommandCommonAvailable(side, command))
		return reject(Reason::UNAVAILABLE);
	const auto * hero = battleGetFightingHero(side);
	if(!hero)
		return reject(Reason::UNAVAILABLE);
	HeroOrderState result;
	result.command = command;
	result.issuedRound = battleGetRound();
	if(result.issuedRound < 1)
		return reject(Reason::UNAVAILABLE);
	battleCaptureHeroOrderModifiers(side, result, true);

	if(heroCommands::isStance(command))
	{
		if(!targetUnitIds.empty())
			return reject(Reason::TARGET_COUNT);
		auto positions = battleStancePositions(side);
		if(positions.empty())
			return reject(Reason::NO_RECIPIENT);
		if(heroCommands::needsUnmovedStack(command))
		{
			// In the middle of a round the stance is too late for the stacks that have moved; the next round covers them.
			for(const auto & position : positions)
				if(getBattle()->changedPlaceThisRound(position.unitId))
					result.holdBrokenUnitIds.push_back(position.unitId);
			std::ranges::sort(result.holdBrokenUnitIds);
			result.anchors = std::move(positions);
		}
		return battleFinalizeHeroOrderState(side, result);
	}
	if(targetUnitIds.size() != 1)
		return reject(Reason::TARGET_COUNT);
	const auto target = targetUnitIds.front();
	const auto reason = command == HeroCommand::FOCUS_FIRE
		? battleFocusFireTargetRejection(side, command, target)
		: battleOwnStackOrderRejection(side, command, battleGetUnitByID(target));
	if(reason != Reason::NONE)
		return reject(reason);
	result.primaryTargetUnitId = target;
	return battleFinalizeHeroOrderState(side, result);
}

heroCommands::TargetRejection CBattleInfoCallback::battleOwnStackOrderRejection(BattleSide side, HeroCommand command,
	const battle::Unit * target) const
{
	using Reason = heroCommands::TargetRejection;
	const auto reason = battleOwnOrderUnitRejection(side, target);
	if(reason != Reason::NONE || command != HeroCommand::SECOND_WIND)
		return reason;
	const auto state = target->acquireState();
	const bool spentActivation = target->moved() || (state && state->defending);
	if(!spentActivation || newHorizonsSwiftRebirth::blocksAdditionalActivation(*target, battleGetRound()))
		return Reason::ACTIVATION_UNSPENT;
	return heroCommands::hadSecondWind(*target) ? Reason::RECENT_SECOND_WIND : Reason::NONE;
}
