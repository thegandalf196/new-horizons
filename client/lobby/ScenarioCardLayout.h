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

/// The upper part of the scenario card, in card coordinates: description, conditions and flags.
///
/// The original card has no room for a second row of choices. These boxes are laid out again
/// from strips of the original picture, with a lower description and two-line conditions.
/// The difficulty below them is a widget of its own (DifficultyCard).
namespace scenarioCardLayout
{
inline constexpr int LEFT = 14;
inline constexpr int WIDTH = 343;
inline constexpr int TOP = 126;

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

inline constexpr std::array<Strip, 11> STRIPS = {{
	{126, 109}, {267, 3}, // description
	{270, 7},
	{277, 34}, {329, 3}, // victory condition
	{332, 1},
	{333, 34}, {386, 3}, // loss condition
	{389, 7},
	{396, 25}, // allies and enemies
	{421, 8}
}};

/// Where the strip with this index begins.
constexpr int stripTop(size_t index)
{
	return TOP + stripsHeight(std::span(STRIPS).first(index));
}

inline constexpr int VICTORY_TOP = stripTop(3);
inline constexpr int LOSS_TOP = stripTop(6);
inline constexpr int FLAGS_TOP = stripTop(9);
inline constexpr int DIFFICULTY_TOP = stripTop(STRIPS.size());

inline constexpr int DESCRIPTION_TEXT_TOP = 149;
inline constexpr int DESCRIPTION_TEXT_HEIGHT = 83;

/// Position inside a condition box: icon, then heading over text.
inline constexpr int CONDITION_ICON_LEFT = 22;
inline constexpr int CONDITION_ICON_DROP = 7;
inline constexpr int CONDITION_TEXT_LEFT = 60;
inline constexpr int CONDITION_HEADING_DROP = 2;
inline constexpr int CONDITION_TEXT_DROP = 17;
}
