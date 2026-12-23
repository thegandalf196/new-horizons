/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/Rect.h"

/// Where the waiting-choice arrow and its number stand on a hero's portrait, relative to the portrait.
namespace heroChoiceMarkerLayout
{
constexpr int EDGE = 1; ///< between the arrow and the portrait's right and lower edges
constexpr int DIGIT_WIDTH = 7;
constexpr int OUTLINE = 1;
constexpr int CLICK_MARGIN = 1; ///< around the arrow and its number

inline Point arrowPosition(const Point & portrait, const Point & arrow)
{
	return portrait - arrow - Point(EDGE, EDGE);
}

/// The part of the portrait that opens the choice: the arrow, its number and the margin, up to the
/// portrait's corner. The rest of the portrait keeps its own click.
inline Rect clickArea(const Point & portrait, const Point & arrow, size_t count)
{
	const int digits = count > 9 ? 2 : 1;
	const Point corner = arrowPosition(portrait, arrow) - Point(digits * DIGIT_WIDTH + OUTLINE + CLICK_MARGIN, CLICK_MARGIN);
	return Rect(corner, portrait - corner);
}
}
