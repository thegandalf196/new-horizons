/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "PassiveDivineMandate.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "Unit.h"
#include <algorithm>

namespace newHorizonsPassiveDivineMandate
{
OrderRiders activeOrderRiders(const CBattleInfoCallback & battle, const battle::Unit * unit,
	const std::vector<HeroOrderState> & orders)
{
	if(!battle.getBattle() || !unit)
		return {};
	const auto side = battle.playerToSide(battle.battleGetOwner(unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return {};
	Policy active;
	for(const auto & order : orders)
	{
		// The riders belong to the Orders; a stance covers the army all the time and carries none.
		if(!order.passiveDivineMandate || heroCommands::isStance(order.command)
			|| !battle.battleOrderBenefitAppliesTo(order, side, unit))
			continue;
		// Several live Orders never multiply the same perk. Each snapshot is an
		// issuing-time policy; no installed/current hero content is consulted.
		active.rank = std::max(active.rank, order.passiveDivineMandate->rank);
		active.perks |= order.passiveDivineMandate->perks;
	}
	return orderRiders(active);
}

OrderRiders activeOrderRiders(const CBattleInfoCallback & battle, const battle::Unit * unit)
{
	if(!battle.getBattle() || !unit)
		return {};
	const auto side = battle.playerToSide(battle.battleGetOwner(unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return {};
	if(const auto lease = battle.preparedHeroOrderStates(side))
		return activeOrderRiders(battle, unit, *lease);
	return activeOrderRiders(battle, unit, battle.getBattle()->getHeroOrderStates(side));
}
}
