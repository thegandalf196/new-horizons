/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../CObstacleInstance.h"
#include "../CUnitState.h"
#include "../MeleeReturnDestination.h"
#include "../NewHorizonsSecretTunnel.h"
#include "../ObstacleTriggerQueries.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::walking
{
bool engagementPath(const CBattleInfoCallback & battle, const Engagement & engagement, EngagementParty & party, Roll roll,
	bool chances, EngagementSpent & spent, Outcome & outcome)
{
	auto * mover = party.get(engagement.attacker);
	for(int step = 0; mover && step < static_cast<int>(engagement.leg.path.size()); ++step)
	{
		mover->state().setPosition(engagement.leg.path[step]);
		for(int index = 0; index < static_cast<int>(engagement.blows.size()); ++index)
		{
			const auto & blow = engagement.blows[index];
			auto * shooter = blow.role == BlowRole::OVERWATCH && blow.pathStep == step ? party.get(blow.actor) : nullptr;
			if(!shooter || !engagementGateHolds(battle, blow, shooter->state(), mover->state(), 0, false, 0))
				continue;
			auto result = engagementStrike(battle, party, blow, index, *shooter, *mover, roll, chances, spent, outcome);
			walkRecord(engagement, outcome, blow.victim, false, result.damage, result.kills);
			outcome.blows.push_back(std::move(result));
		}
		bool stops = false;
		for(const auto & hazard : engagement.leg.hazards)
		{
			const auto obstacle = hazard.step == step ? battle.battleGetObstacleByID(hazard.obstacle) : nullptr;
			const auto * spell = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
			if(spell && mover->state().alive())
			{
				auto & state = mover->state();
				const auto count = state.getCount();
				const auto damage = obstacleTriggers::strike(battle, state, *spell);
				if(!state.alive() && walkRises(state))
					spent.rose = true;
				walkRecord(engagement, outcome, state.unitId(), false, damage, count - state.getCount());
			}
			stops = stops || (hazard.step == step && hazard.stops);
		}
		if(stops || !mover->state().alive())
			return false;
	}
	if(mover && engagement.leg.from.isValid())
		mover->state().setPosition(engagement.leg.from);
	spent.previousDamage = 0;
	spent.provokerFrozen = false;
	return true;
}

void engagementReturn(const CBattleInfoCallback & battle, const Engagement & engagement, EngagementParty & party,
	BattleHex start, const EngagementSpent & spent)
{
	auto * mover = party.get(engagement.attacker);
	if(!mover || !mover->state().alive() || !engagement.leg.from.isValid() || engagement.leg.from == start)
		return;
	// Dread Cavalry's reduced budget for the way back is refused when the attack is described.
	auto & state = mover->state();
	if(newHorizonsSecretTunnel::returnsFrom(battle, state, start))
	{
		state.setPosition(start);
		return;
	}
	// The way back, when the action asks for it (returnAfterMeleeStrike's third target).
	if(!engagement.leg.returns || spent.ended || !state.hasBonusOfType(BonusType::RETURN_AFTER_STRIKE) || state.hasBonusOfType(BonusType::NOT_ACTIVE)
		|| state.hasBonusOfType(BonusType::BIND_EFFECT))
		return;
	if(const auto destination = battleMovement::meleeReturnDestination(battle, state, start,
		static_cast<int>(state.getMovementRange(0))))
		state.setPosition(*destination);
}
}

VCMI_LIB_NAMESPACE_END
