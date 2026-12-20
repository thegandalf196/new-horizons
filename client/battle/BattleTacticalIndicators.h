/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHexArray.h"

namespace battleTacticalIndicators
{
/// The outline vertices begin at the top tip and proceed clockwise.
inline bool boundaryEdge(const BattleHexArray & region, BattleHex hex, size_t edge)
{
	static constexpr BattleHex::EDir directions[] = {
		BattleHex::TOP_RIGHT, BattleHex::RIGHT, BattleHex::BOTTOM_RIGHT,
		BattleHex::BOTTOM_LEFT, BattleHex::LEFT, BattleHex::TOP_LEFT};
	if(edge >= 6 || !region.contains(hex))
		return false;
	const auto neighbor = hex.cloneInDirection(directions[edge], false);
	return !neighbor.isAvailable() || !region.contains(neighbor);
}

inline bool showOrdinaryIndicators(bool spell, bool creatureAbility, bool order, bool tactics)
{
	return !spell && !creatureAbility && !order && !tactics;
}
}
