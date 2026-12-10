/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentMultiTargetChooser.h"
#include "TentMultiTargetPlan.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include <algorithm>
#include <limits>
#include <tuple>

namespace tentActions
{
namespace
{
BattleAction makeTentAction(const battle::Unit * healer)
{
	BattleAction action;
	action.side = healer->unitSide();
	action.stackNumber = healer->unitId();
	action.actionType = EActionType::STACK_HEAL;
	return action;
}

std::optional<BattleAction> chooseGroveSanctuary(const Context & context)
{
	using Rank = std::tuple<int32_t, int64_t, int>;
	std::optional<Rank> best;
	BattleHex bestHex = BattleHex::INVALID;
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex hex(index);
		if(!hex.isAvailable())
			continue;
		const auto planned = planMultiTarget(context, {battle::Destination(hex)});
		if(!planned.legal())
			continue;
		const Rank rank{planned.totalRestoredCount(), planned.totalHealedHP(), -index};
		if(!best || rank > *best)
		{
			best = rank;
			bestHex = hex;
		}
	}
	if(!bestHex.isValid())
		return std::nullopt;
	auto action = makeTentAction(context.healer);
	action.aimToHex(bestHex);
	return action;
}

std::optional<BattleAction> chooseEmbalmersPavilion(const Context & context)
{
	using Rank = std::tuple<int64_t, int32_t, int>;
	std::optional<Rank> best;
	BattleHex bestHex = BattleHex::INVALID;
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex hex(index);
		if(!hex.isAvailable())
			continue;
		const auto planned = planMultiTarget(context, {battle::Destination(hex)});
		if(!planned.legal())
			continue;
		int64_t netValue = 0;
		int32_t friendlyRestored = 0;
		for(const auto & heal : planned.heals)
		{
			netValue += heal.friendly ? heal.totalHealedHP() : -heal.totalHealedHP();
			if(heal.friendly)
				friendlyRestored += heal.restoredCount;
		}
		for(const auto & dmg : planned.damages)
			netValue += dmg.friendly ? -dmg.damage : dmg.damage;
		if(netValue <= 0)
			continue;
		const Rank rank{netValue, friendlyRestored, -index};
		if(!best || rank > *best)
		{
			best = rank;
			bestHex = hex;
		}
	}
	if(!bestHex.isValid())
		return std::nullopt;
	auto action = makeTentAction(context.healer);
	action.aimToHex(bestHex);
	return action;
}

std::optional<BattleAction> choosePainAltar(const Context & context)
{
	using Rank = std::tuple<int32_t, int64_t, int64_t, uint32_t, uint32_t>;
	std::optional<Rank> best;
	const battle::Unit * bestDonor = nullptr;
	const battle::Unit * bestRecipient = nullptr;
	for(const auto * donor : context.battle->battleGetAllUnits(false))
	{
		if(!donor || !eligiblePainAltarDonor(context, *donor))
			continue;
		for(const auto * recipient : validPainAltarRecipients(context, *donor))
		{
			const auto planned = planMultiTarget(context, {battle::Destination(donor), battle::Destination(recipient)});
			if(!planned.legal())
				continue;
			const int64_t netGain = planned.totalHealedHP() - planned.donorSacrificeHP;
			if(netGain <= 0)
				continue;
			auto donorState = donor->acquireState();
			int64_t sacrifice = planned.donorSacrificeHP;
			donorState->damageShadowGiftSacrifice(sacrifice);
			const int32_t donorLost = donor->getCount() - donorState->getCount();
			const Rank rank{planned.totalRestoredCount() - donorLost, netGain,
				donorState->getAvailableHealth(),
				std::numeric_limits<uint32_t>::max() - recipient->unitId(),
				std::numeric_limits<uint32_t>::max() - donor->unitId()};
			if(!best || rank > *best)
			{
				best = rank;
				bestDonor = donor;
				bestRecipient = recipient;
			}
		}
	}
	if(!bestDonor || !bestRecipient)
		return std::nullopt;
	auto action = makeTentAction(context.healer);
	action.aimToUnit(bestDonor);
	action.aimToUnit(bestRecipient);
	return action;
}

std::optional<BattleAction> chooseSingleTargetC2(const Context & context)
{
	using Rank = std::tuple<int32_t, int64_t, uint32_t>;
	std::optional<Rank> best;
	const battle::Unit * bestTarget = nullptr;
	for(const auto * unit : context.battle->battleGetAllUnits(false))
	{
		if(!unit)
			continue;
		const auto planned = planMultiTarget(context, {battle::Destination(unit)});
		if(!planned.legal() || planned.totalHealedHP() <= 0)
			continue;
		const Rank rank{planned.totalRestoredCount(), planned.totalHealedHP(),
			std::numeric_limits<uint32_t>::max() - unit->unitId()};
		if(!best || rank > *best)
		{
			best = rank;
			bestTarget = unit;
		}
	}
	if(!bestTarget)
		return std::nullopt;
	auto action = makeTentAction(context.healer);
	action.aimToUnit(bestTarget);
	return action;
}
}

std::optional<BattleAction> chooseMultiTargetAction(const Context & context)
{
	switch(context.kind)
	{
	case Kind::GROVE_SANCTUARY:
		return chooseGroveSanctuary(context);
	case Kind::EMBALMERS_PAVILION:
		return chooseEmbalmersPavilion(context);
	case Kind::PAIN_ALTAR:
		return choosePainAltar(context);
	case Kind::SHADOW_APOTHECARY:
	case Kind::ELEMENTAL_SANCTUARY:
		return chooseSingleTargetC2(context);
	default:
		return std::nullopt;
	}
}
}
