/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/Rect.h"

/// Where the hero's level and experience stand in the info box of the adventure map.
/// Positions are relative to the hero picture ADSTATHR unless stated otherwise.
namespace infoBarLayout
{
/// Rows of ADSTATHR above its army: portrait, name and primary skills.
constexpr int HEADER_HEIGHT = 68;
constexpr int PICTURE_HEIGHT = 166;
/// Height of the row between header and army; the box grows upward by as much.
constexpr int ROW_HEIGHT = 16;

/// The box and its frame in AdvMap.pcx, and where the box shows ADSTATHR on that frame.
constexpr int FRAME_LEFT = 601;
constexpr int FRAME_TOP = 390;
constexpr int FRAME_WIDTH = 199;
inline const Point PICTURE_ON_FRAME(13, 10);

enum class Experience
{
	HIDDEN, ///< heroes without New Horizons development keep the original box
	IN_STOCK_BOX, ///< the box keeps its size
	OWN_ROW ///< the box grows upward by ROW_HEIGHT
};

inline Experience experiencePlace(bool heroHasReadout, bool roomAbove)
{
	if(!heroHasReadout)
		return Experience::HIDDEN;
	return roomAbove ? Experience::OWN_ROW : Experience::IN_STOCK_BOX;
}

struct ExperiencePositions
{
	Rect bar;
	Rect barHelp; ///< status bar text and right-click help
	Rect level; ///< the same for the level; its text is centred vertically
	bool levelAlone; ///< only the number, at the right end
};

/// The bar stands below the name field and has its width; the level stands below the portrait.
inline const ExperiencePositions OWN_ROW{Rect(63, 71, 111, 12), Rect(63, 69, 111, 16), Rect(4, 69, 57, 16), false};
/// The level ends the name field; a flat bar fills the gap between header and army.
inline const ExperiencePositions IN_STOCK_BOX{Rect(3, 67, 171, 6), Rect(3, 66, 171, 7), Rect(153, 2, 19, 16), true};
/// What the level leaves of the name field.
constexpr int NAME_WIDTH = 86;

/// The frame's upper part with the leather of the new row, drawn over the stock frame once the box has grown.
inline Rect grownFrameSource()
{
	return Rect(FRAME_LEFT, FRAME_TOP, FRAME_WIDTH, PICTURE_ON_FRAME.y + HEADER_HEIGHT + ROW_HEIGHT);
}
}
