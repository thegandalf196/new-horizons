/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "FightingTroops.h"

#include "HardLeadershipAdmission.h"
#include "NewHorizonsLeadership.h"
#include "../../battle/CBattleInfoCallback.h"
#include "../../battle/Unit.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../mapObjects/army/CStackInstance.h"

namespace newHorizonsHeroes
{
TroopCounts fightingTroops(const CGHeroInstance * hero, const CCreatureSet & army)
{
	TroopCounts result;
	if(!hero || !hardLeadership::active(*hero) || leadershipBypassed(hero))
	{
		for(const auto & [slot, stack] : army.Slots())
			result[slot] = stack->getCount();
		return result;
	}
	const auto limits = hardLeadership::limits(*hero, hardLeadership::slotsOf(army));
	for(const auto & stack : limits)
		if(const auto fighting = std::min(stack.count, stack.maximum); fighting > 0)
			result[stack.slot] = static_cast<TQuantity>(fighting);
	if(result.empty())
		for(const auto & stack : limits)
			result[stack.slot] = 1;
	return result;
}

TroopCounts fightingTroops(const CCreatureSet & army)
{
	return fightingTroops(dynamic_cast<const CGHeroInstance *>(&army), army);
}

TroopCounts waitingTroops(const CBattleInfoCallback & battle, BattleSide side)
{
	TroopCounts result;
	const auto * army = battle.battleGetArmyObject(side);
	if(!army)
		return result;
	for(const auto & [slot, stack] : army->Slots())
	{
		const SlotID place = slot;
		// Units that joined later never have a lower id than the original stack.
		const battle::Unit * original = nullptr;
		for(const auto * unit : battle.battleGetUnitsIf([side, place](const battle::Unit * candidate)
			{ return candidate->unitSide() == side && candidate->unitSlot() == place; }))
			if(!original || unit->unitId() < original->unitId())
				original = unit;
		const auto waiting = stack->getCount() - (original ? original->unitBaseAmount() : 0);
		if(waiting > 0)
			result[slot] = waiting;
	}
	return result;
}
}
