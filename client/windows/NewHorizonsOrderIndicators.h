/*
 * NewHorizonsOrderIndicators.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once
#include "NewHorizonsOrderBadgeHelp.h"
#include "../battle/NewHorizonsOrderPresentation.h"
#include "../battle/NewHorizonsBattleStatus.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"

namespace newHorizonsOrderIndicators
{
struct OrderIndicator
{
	HeroCommand command = HeroCommand::NONE;
	std::string label;
	std::string description;
};

inline bool ordinaryOrderStack(const CStack * stack)
{
	return stack && stack->alive() && !stack->isGhost() && !stack->isTurret()
		&& !stack->hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& stack->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER;
}

inline std::vector<OrderIndicator> activeOrderIndicators(const CStack * stack)
{
	std::vector<OrderIndicator> result;
	if(!ordinaryOrderStack(stack) || !stack->getBattle())
		return result;

	const auto * battle = stack->getBattle();
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	for(const auto & order : battle->battleGetHeroOrderStates(side))
	{
		const auto * state = &order;
		if(!state->hasScheduledRecipients(battle->battleGetRound()))
			continue;

		const bool own = battle->playerToSide(battle->battleGetOwner(stack)) == side;
		bool applies = false;
		std::string suffix;
		std::string detail;
		switch(state->command)
		{
		case HeroCommand::PRESS_THE_ATTACK:
		case HeroCommand::SPREAD_OUT:
			applies = own;
			break;
		case HeroCommand::HOLD_THE_LINE:
		case HeroCommand::VOLLEY:
			if(own)
			{
				const auto * anchor = state->anchorFor(stack->unitId());
				applies = anchor && !state->containsHoldBroken(stack->unitId())
					&& anchor->position == stack->getPosition().toInt();
			}
			break;
		case HeroCommand::FOCUS_FIRE:
			applies = !own && state->primaryTargetUnitId == stack->unitId();
			suffix = "marked target";
			break;
		case HeroCommand::FEINT:
		case HeroCommand::STAND_READY:
			applies = own && state->primaryTargetUnitId == stack->unitId();
			break;
		case HeroCommand::SECOND_WIND:
			applies = own && state->primaryTargetUnitId == stack->unitId();
			suffix = state->secondWindActive ? "extra activation" : "ready";
			break;
		default:
			break;
		}

		if(own)
			applies = applies && battle->battleOrderBenefitAppliesTo(*state, side, stack);
		else if(applies)
			applies = vstd::contains_if(battle->battleAliveUnits(), [&](const battle::Unit * recipient)
			{
				return battle->battleOrderBenefitAppliesTo(*state, side, recipient);
			});

		if(applies)
		{
			const auto name = newHorizonsOrderPresentation::commandName(state->command);
			std::string description = name + (suffix.empty() ? "" : " — " + suffix)
				+ (detail.empty() ? "" : "\n" + detail);
			const auto sourceExpiry = newHorizonsOrderBadgeHelp::sourceAndExpiry(
				*state, side, battle->battleGetRound());
			if(!sourceExpiry.empty())
				description += "\n" + sourceExpiry.toString(&GAME->translator());
			description += "\nNot a spell and cannot be dispelled.";
			result.push_back({state->command, suffix.empty() ? name : name + ": " + suffix,
				std::move(description)});
		}
	}
	return result;
}
}
