/*
 * NewHorizonsOptionsLayout.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

/// Vertical positions of the NH Options tab. The rows of match rules flow down from the top of the
/// panel; the footer keeps its place at the bottom however many rows there are.
namespace newHorizonsOptionsLayout
{
constexpr int SLIDER_Y = 18;
constexpr int SLIDER_HELP_Y = 38;
constexpr int SLIDER_SPACING = 4;
constexpr int TOGGLE_TEXT_X = 40;
constexpr int TOGGLE_HELP_Y = 17;
constexpr int TOGGLE_SPACING = 2;

constexpr int sliderRowHeight(int helpHeight)
{
	return SLIDER_HELP_Y + helpHeight + SLIDER_SPACING;
}

constexpr int toggleRowHeight(int helpHeight)
{
	return TOGGLE_HELP_Y + helpHeight + TOGGLE_SPACING;
}

constexpr int LEADERSHIP_HELP = 39;
constexpr int NEUTRAL_ARMY_HELP = 39;
constexpr int RECRUITMENT_GROWTH_HELP = 26;
constexpr int TOGGLE_HELP = 26;
constexpr int ONE_LINE_HELP = 14; ///< Fog of War and Tournament
constexpr int TOURNAMENT_BUTTON_Y = -5; ///< the schedule button ends above the line with the days

constexpr int FIRST_ROW_Y = 92;
constexpr int PANEL_BOTTOM = 573; ///< the panel's lower frame line
constexpr int FOOTER_LINE_Y = 527;
constexpr int FOOTER_ROW_Y = 537;
constexpr int FOOTER_BOX_Y = 3; ///< checkbox and button share the middle of the footer
constexpr int FOOTER_HELP = 14;
}
