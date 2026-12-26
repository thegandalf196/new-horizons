/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapping/CMap.h"

namespace historicalWorldTest
{
/// Versions before the item effects do not have the mark of a wholly Undead army, and their format refuses
/// it. Call this before a test writes a whole game in an older format.
inline void dropUndeadArmyMarks(CGameState & state)
{
	const auto mark = Selector::type()(BonusType::UNDEAD_ARMY);
	for(auto * army : state.getMap().getObjects<CArmedInstance>())
		army->removeBonuses(mark);
	for(const auto hero : state.getMap().getHeroesInPool())
		state.getMap().tryGetFromHeroPool(hero)->removeBonuses(mark);
}
}
