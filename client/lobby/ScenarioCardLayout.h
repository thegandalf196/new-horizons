/*
 * ScenarioCardLayout.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <array>
#include <span>

/// The scenario card above its last box, in card coordinates: name, description, conditions and flags.
///
/// The original card has no room for a second row of choices. These boxes are laid out again
/// from strips of the original picture, with two-line conditions. The last box is a widget of its
/// own: MapFactsPanel while a new game chooses its map, DifficultyCard everywhere else.
/// Both have one height, so the conditions keep their place.
namespace scenarioCardLayout
{
inline constexpr int LEFT = 14;
inline constexpr int WIDTH = 343;

/// Full-width strip of the original card, copied below the previous one.
struct Strip
{
	int source;
	int height;
};

constexpr int stripsHeight(std::span<const Strip> strips)
{
	int total = 0;
	for(const auto & strip : strips)
		total += strip.height;
	return total;
}

/// From the gap under the description to the last box.
inline constexpr std::array<Strip, 9> LOWER_STRIPS = {{
	{270, 7},
	{277, 34}, {329, 3}, // victory condition
	{332, 1},
	{333, 34}, {386, 3}, // loss condition
	{389, 7},
	{396, 25}, // allies and enemies
	{421, 8}
}};

/// How far below the top of the lower strips the one with this index begins.
constexpr int lowerStripDrop(size_t index)
{
	return stripsHeight(std::span(LOWER_STRIPS).first(index));
}

inline constexpr int VICTORY_DROP = lowerStripDrop(1);
inline constexpr int LOSS_DROP = lowerStripDrop(4);
inline constexpr int FLAGS_DROP = lowerStripDrop(7);
inline constexpr int LAST_BOX_DROP = lowerStripDrop(LOWER_STRIPS.size());

/// Every screen has its conditions in the same place.
inline constexpr int LOWER_TOP = 263;
/// The last box ends here on every screen, just above the row of large buttons.
inline constexpr int CARD_BOTTOM = 522;

/// Choosing the map: the description begins directly under one row of buttons.
inline constexpr int MAP_STEP_TOP = 100;
inline constexpr std::array<Strip, 3> MAP_STEP_STRIPS = {{ {125, 110}, {150, 50}, {267, 3} }};
static_assert(MAP_STEP_TOP + stripsHeight(MAP_STEP_STRIPS) == LOWER_TOP);
/// The box of the map facts.
inline constexpr std::array<Strip, 3> MAP_FACTS_STRIPS = {{ {125, 110}, {150, 24}, {267, 3} }};
static_assert(LOWER_TOP + LAST_BOX_DROP + stripsHeight(MAP_FACTS_STRIPS) == CARD_BOTTOM);

/// Everywhere else: the description keeps its original top.
inline constexpr int MATCH_TOP = 125;
inline constexpr std::array<Strip, 3> MATCH_STRIPS = {{ {125, 110}, {150, 25}, {267, 3} }};
static_assert(MATCH_TOP + stripsHeight(MATCH_STRIPS) == LOWER_TOP);

/// One more line in the box of the name, on screens without buttons there.
inline constexpr int SUMMARY_TOP = 60;
inline constexpr std::array<Strip, 3> SUMMARY_STRIPS = {{ {30, 25}, {60, 9}, {69, 6} }};
inline constexpr int SUMMARY_TEXT_TOP = 76; ///< players and levels, under the name

inline constexpr int DESCRIPTION_LEFT = 26;
inline constexpr int DESCRIPTION_WIDTH = 320;
inline constexpr int DESCRIPTION_HEADING_DROP = 7;
inline constexpr int DESCRIPTION_TEXT_DROP = 24;
inline constexpr int DESCRIPTION_BOTTOM_GAP = 6; ///< from the end of the text to the lower strips

/// Position inside a condition box: icon, then heading over text.
inline constexpr int CONDITION_ICON_LEFT = 22;
inline constexpr int CONDITION_ICON_DROP = 7;
inline constexpr int CONDITION_TEXT_LEFT = 60;
inline constexpr int CONDITION_HEADING_DROP = 2;
inline constexpr int CONDITION_TEXT_DROP = 17;
}
