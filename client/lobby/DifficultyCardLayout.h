/*
 * DifficultyCardLayout.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "ScenarioCardLayout.h"

/// The two difficulty boxes, in coordinates of the widget, wherever it is placed:
/// the chess pieces, and the starting resources directly under them.
namespace difficultyCardLayout
{
inline constexpr int WIDTH = scenarioCardLayout::WIDTH;

inline constexpr std::array<scenarioCardLayout::Strip, 5> STRIPS = {{
	{429, 68}, // map difficulty, chess pieces and rating
	{421, 7},
	{429, 19}, // heading of the starting resources
	{336, 40}, {386, 3} // steps and amounts
}};
inline constexpr int HEIGHT = scenarioCardLayout::stripsHeight(STRIPS);

inline constexpr int HEADING_TOP = 1;
inline constexpr int MAP_DIFFICULTY_LEFT = 19;
inline constexpr int MAP_DIFFICULTY_CENTER = 48;
inline constexpr int PLAY_CENTER = 176;
inline constexpr int RATING_LEFT = 276;
inline constexpr int RATING_CENTER = 297;
inline constexpr int VALUE_CENTER = 43;
inline constexpr int PIECE_LEFT = 96;
inline constexpr int PIECE_PITCH = 32;
inline constexpr int PIECE_TOP = 21;

inline constexpr int RESOURCES_TOP = 75;
static_assert(RESOURCES_TOP == STRIPS[0].height + STRIPS[1].height);
inline constexpr int RESOURCES_HEIGHT = HEIGHT - RESOURCES_TOP;

/// Inside the box of the starting resources. One button per step, cut from the wide option button of the same screen.
inline constexpr int STEP_WIDTH = 64;
inline constexpr int STEP_HEIGHT = 20;
inline constexpr int STEP_PITCH = 66;
inline constexpr int STEP_LEFT = 6;
inline constexpr int STEP_TOP = 21;
inline constexpr int STEP_EDGE = 6;

inline constexpr int AMOUNTS_LEFT = 6;
inline constexpr int AMOUNTS_RIGHT = 336;
inline constexpr int AMOUNTS_TOP = 42;
inline constexpr int AMOUNT_TEXT_GAP = 23;
}
