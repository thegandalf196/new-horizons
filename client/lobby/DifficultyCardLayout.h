/*
 * DifficultyCardLayout.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "ScenarioCardLayout.h"

/// The difficulty boxes, in coordinates of the widget, wherever it is placed: the chess pieces, and
/// under them one box for the resources of the player and one for those of the computer.
/// Only this file knows where they stand; STRIPS must draw a frame under each.
namespace difficultyCardLayout
{
inline constexpr int WIDTH = scenarioCardLayout::WIDTH;

inline constexpr std::array<scenarioCardLayout::Strip, 9> STRIPS = {{
	{429, 68}, // map difficulty, chess pieces and rating
	{421, 7},
	{277, 43}, {330, 2}, // resources of the player
	{332, 1}, {276, 1},
	{277, 43}, {330, 2}, // resources of the computer
	{332, 1}
}};
/// Whole height of the card. A screen that places it leaves this much room.
inline constexpr int HEIGHT = scenarioCardLayout::stripsHeight(STRIPS);
static_assert(HEIGHT == 168);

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

inline constexpr int HUMAN_RESOURCES_TOP = scenarioCardLayout::stripsHeight(std::span(STRIPS).first(2));
inline constexpr int COMPUTER_RESOURCES_TOP = scenarioCardLayout::stripsHeight(std::span(STRIPS).first(6));
inline constexpr int RESOURCES_HEIGHT = STRIPS[2].height + STRIPS[3].height;

/// Inside each box of resources: title, arrow, step and arrow on one line, the amounts under it.
inline constexpr int LINE_CENTER = 13;
inline constexpr int TITLE_LEFT = 11;
inline constexpr int ARROW_SIZE = 16;
inline constexpr int ARROW_TOP = LINE_CENTER - ARROW_SIZE / 2;
inline constexpr int PREVIOUS_LEFT = 217;
inline constexpr int NEXT_LEFT = 319;
inline constexpr int STEP_CENTER = (PREVIOUS_LEFT + ARROW_SIZE + NEXT_LEFT) / 2;

inline constexpr int AMOUNTS_LEFT = 7;
inline constexpr int AMOUNTS_RIGHT = 334;
inline constexpr int AMOUNTS_TOP = 24;
inline constexpr int AMOUNT_TEXT_GAP = 23;
}
