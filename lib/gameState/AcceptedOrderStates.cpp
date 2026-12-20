/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AcceptedOrderStates.h"
#include "../battle/BattleInfo.h"
#include "../battle/NewHorizonsStaffbreaker.h"
#include "../networkPacks/PacksForClientBattle.h"

void commitAcceptedOrderStates(BattleInfo & battle, const StartAction & pack, bool canonicalOrder,
	const std::optional<PreCombatOrderState> & acceptedPreCombatOrderState)
{
	const auto side = pack.ba.side;
	if(canonicalOrder)
	{
		newHorizonsStaffbreaker::consumeOnOrder(battle, side);
		if(pack.preserveOtherOrders)
			battle.setHeroOrderState(side, pack.orderState);
		else
			battle.setHeroOrderStates(side,
				pack.orderState ? std::vector<HeroOrderState>{*pack.orderState} : std::vector<HeroOrderState>{});
		if(acceptedPreCombatOrderState)
			battle.setPreCombatOrderState(side, *acceptedPreCombatOrderState);
	}
	else
	{
		battle.setHeroOrderStates(side, {});
		battle.getSide(side).activeOrder = pack.ba.command;
	}
}
