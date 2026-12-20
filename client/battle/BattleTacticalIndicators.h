/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/BattleRangedShotPreview.h"
#include "../../lib/Color.h"

#include <algorithm>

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

/// The battle options can hide the firing overlay and the attack of opportunity
/// outlines separately; both also give way to spell, ability, Order and tactics targeting.
struct OverlayVisibility
{
	bool firing = false;
	bool opportunity = false;
};

inline OverlayVisibility overlayVisibility(bool ordinaryIndicators, bool firingOption, bool opportunityOption)
{
	return {ordinaryIndicators && firingOption, ordinaryIndicators && opportunityOption};
}

/// The firing mark of one hex: a green, yellow or grey hex.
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

inline constexpr int FIRING_CELL_WIDTH = 45;
inline constexpr int FIRING_CELL_HEIGHT = 52;

/// How far a pixel of a battle cell lies inside the hex: 0 on the stock grid line,
/// growing by one per pixel column on the sides and per row on the slanted edges,
/// negative outside the hex.
constexpr int cellEdgeDistance(int x, int y)
{
	const auto slanted = [](int column, int row)
	{
		const int offset = column - (20 - 2 * row);
		if(offset >= -1 && offset <= 1)
			return 0;
		return offset < -1 ? -1 : offset / 2;
	};
	const int mirroredX = FIRING_CELL_WIDTH - 1 - x;
	const int mirroredY = FIRING_CELL_HEIGHT - 1 - y;
	int distance = std::min({x, mirroredX, y, mirroredY});
	distance = std::min({distance, slanted(x, y), slanted(mirroredX, y), slanted(x, mirroredY),
		slanted(mirroredX, mirroredY)});
	return distance;
}

/// One pixel of a firing cell. The category colour sits on a thin border inset
/// from the grid line, backed by a dark pixel for contrast on bright terrain, with
/// only a faint fill. A border keeps one tone on shaded and unshaded hexes alike,
/// so the stock movement shading stays the only difference between them.
constexpr ColorRGBA firingCellPixel(FiringMark mark, int x, int y)
{
	constexpr int BORDER = 2;
	if(mark == FiringMark::NONE)
		return {};
	const int distance = cellEdgeDistance(x, y);
	const bool blocked = mark == FiringMark::BLOCKED;
	const ColorRGBA line = mark == FiringMark::FULL ? ColorRGBA(104, 214, 78, 205)
		: mark == FiringMark::HALF ? ColorRGBA(242, 202, 68, 205) : ColorRGBA(178, 178, 172, 190);
	if(distance == BORDER)
		return line;
	if(distance == BORDER + 1)
		return blocked ? ColorRGBA(12, 12, 12, 100) : ColorRGBA(static_cast<uint8_t>(line.r / 8), static_cast<uint8_t>(line.g / 8),
			static_cast<uint8_t>(line.b / 12), 100);
	if(distance > BORDER + 1)
		return blocked ? ColorRGBA(0, 0, 0, 20) : ColorRGBA(line.r, line.g, line.b, 16);
	return {};
}
}
