/*
 * FocusFireQueries.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "NewHorizonsWarcast.h"
#include "FocusFireQueries.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "SideInBattle.h"
#include "Unit.h"

namespace
{
bool scheduledFocusFire(const std::optional<HeroOrderState> & order, int round, std::optional<uint32_t> unitId)
{
	return order && (unitId ? order->scheduledFor(*unitId, round) : order->hasScheduledRecipients(round));
}
}

bool CBattleInfoCallback::battleIsFocusFireTargetActive(BattleSide side) const
{
	const auto mark = battleGetFocusFireState(side);
	const auto order = battleGetHeroOrderState(side, HeroCommand::FOCUS_FIRE);
	if(!mark || !scheduledFocusFire(order, battleGetRound(), std::nullopt))
		return false;
	const auto * target = battleGetUnitByID(mark->targetUnitId);
	return target && target->alive() && !target->isGhost() && battleGetOwner(target) != sideToPlayer(side);
}

bool CBattleInfoCallback::battleIsFocusFireBlow(const battle::Unit * attacker, const battle::Unit * defender,
	bool secondaryAttack) const
{
	if(secondaryAttack || !getBattle() || !attacker || !defender || !attacker->alive() || attacker->isGhost()
		|| !defender->alive() || defender->isGhost() || battleGetOwner(attacker) == battleGetOwner(defender))
		return false;
	const auto side = playerToSide(battleGetOwner(attacker));
	if(!battleIsFocusFireRecipient(attacker, side))
		return false;
	const auto mark = battleGetFocusFireState(side);
	const auto order = battleGetHeroOrderState(side, HeroCommand::FOCUS_FIRE);
	return mark && scheduledFocusFire(order, battleGetRound(), attacker->unitId())
		&& mark->targetUnitId == defender->unitId()
		&& std::binary_search(mark->recipientUnitIds.begin(), mark->recipientUnitIds.end(), attacker->unitId());
}

int CBattleInfoCallback::battleFocusFirePercent(BattleSide side, uint32_t attacker) const
{
	const auto mark = battleGetFocusFireState(side);
	const auto order = battleGetHeroOrderState(side, HeroCommand::FOCUS_FIRE);
	if(!mark || !order)
		return 0;
	const int value = order->crownAndAltarAppliesTo(attacker) ? order->crownAndAltarFocusFirePercent : mark->rangedDamagePercent;
	const int potency = heroCommands::orderPotency(mark->rangedDamagePercent, value, *order, getBattle()->getMagicRules());
	const auto * hero = battleGetFightingHero(side);
	return hero ? heroCommands::finalPercent(getBattle()->getHeroCommandRules(), *hero, HeroCommand::FOCUS_FIRE,
		potency, order->warcastPercentFor(attacker)) : 0;
}

bool CBattleInfoCallback::battleIsTargetedRangedCommand(const battle::Unit * attacker,
	const battle::Unit * defender, bool shooting, bool secondaryAttack) const
{
	return shooting && battleIsFocusFireBlow(attacker, defender, secondaryAttack);
}

int CBattleInfoCallback::battleTargetedRangedCommandPercent(const battle::Unit * attacker,
	const battle::Unit * defender, bool shooting, bool secondaryAttack) const
{
	return battleIsTargetedRangedCommand(attacker, defender, shooting, secondaryAttack)
		? battleFocusFirePercent(playerToSide(battleGetOwner(attacker)), attacker->unitId()) : 0;
}

void focusFireQueries::validateMarkContext(const CBattleInfoCallback & battle, BattleSide side,
	const SideInBattle & state, bool canonicalOrderRules)
{
	const bool focusFireOrderExists = state.findOrder(HeroCommand::FOCUS_FIRE) != nullptr;
	if(state.focusFire.has_value() != focusFireOrderExists || (focusFireOrderExists && !canonicalOrderRules))
		throw std::runtime_error("Inconsistent New Horizons Focus Fire order state");
	if(!state.focusFire)
		return;
	const auto & mark = *state.focusFire;
	mark.validateShape();
	const auto * order = state.findOrder(HeroCommand::FOCUS_FIRE);
	const bool validLifetime = order && mark.issuedRound == order->issuedRound;
	if(!heroCommands::supportedByRules(battle.getBattle()->getHeroCommandRules(), HeroCommand::FOCUS_FIRE)
		|| !battle.getBattle()->getSideHero(side) || !validLifetime
		|| !battle.battleGetUnitByID(mark.targetUnitId))
		throw std::runtime_error("Invalid New Horizons Focus Fire battle context");
	for(auto id : mark.recipientUnitIds)
	{
		// Ghosts and changed controllers are valid retained, possibly inactive references.
		if(!battle.battleGetUnitByID(id))
			throw std::runtime_error("Invalid New Horizons Focus Fire recipient reference");
	}
}
