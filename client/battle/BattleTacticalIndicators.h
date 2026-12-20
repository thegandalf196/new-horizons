/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/BattleRangedShotPreview.h"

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

/// The firing mark of one hex: a green, yellow or grey crossed bow.
enum class FiringMark : uint8_t
{
	NONE,
	FULL,
	HALF,
	BLOCKED
};

/// Which hexes carry a mark, and which: every hex a unit could stand on within the
/// shooter's Range, and hostile units beyond it. Obstacles, the shooter itself and
/// its allies carry none. `preview` evaluates the shot only for a marked hex.
template<typename Preview>
FiringMark firingMark(bool standable, bool friendlyUnit, bool unit, bool withinRange, const Preview & preview)
{
	if(!standable || friendlyUnit || (!withinRange && !unit))
		return FiringMark::NONE;
	switch(preview())
	{
		case battle::RangedShotPreview::FULL:
			return FiringMark::FULL;
		case battle::RangedShotPreview::REDUCED:
			return FiringMark::HALF;
		case battle::RangedShotPreview::IMPOSSIBLE:
			break;
	}
	return FiringMark::BLOCKED;
}
}
