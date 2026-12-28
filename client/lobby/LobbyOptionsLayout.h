/*
 * LobbyOptionsLayout.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

/// Positions in the Options window of the lobby.
namespace lobbyOptionsLayout
{
inline constexpr int WIDTH = 720;
inline constexpr int HEIGHT = 454;
inline constexpr int TITLE_Y = 23;

inline constexpr int TAB_LEFT = 26;
inline constexpr int TAB_TOP = 45;
inline constexpr int TAB_WIDTH = 220;
inline constexpr int TAB_HEIGHT = 20;
inline constexpr int TAB_PITCH = 224;

inline constexpr int PANEL_LEFT = 22;
inline constexpr int PANEL_TOP = 70;
inline constexpr int PANEL_WIDTH = 676;
inline constexpr int PANEL_HEIGHT = 308;
inline constexpr int PANEL_BOTTOM = PANEL_TOP + PANEL_HEIGHT;

inline constexpr int ROWS_TOP = 83;
inline constexpr int LEFT_COLUMN = 35;
inline constexpr int RIGHT_COLUMN = 370;
inline constexpr int SLIDER_PITCH = 92;
inline constexpr int TOGGLE_PITCH = 62;
inline constexpr int EXTRA_PITCH = 50;
inline constexpr int EXTRA_WIDTH = PANEL_LEFT + PANEL_WIDTH - LEFT_COLUMN - 13;

/// Simultaneous turns are not offered yet. When they are, they take the right half of the page of
/// turn timers, whose explanations in config/widgets/lobbyTurnOptions.json must then be narrower.
inline constexpr bool OFFER_SIMULTANEOUS_TURNS = false;

inline constexpr int FOOTER_TOP = 397;
inline constexpr int DEFAULTS_LEFT = 27;
inline constexpr int OK_WIDTH = 64;
inline constexpr int RESTORE_WIDTH = 102; // config/widgets/buttons/nhOptionsRestore.json
inline constexpr int RESTORE_LEFT = PANEL_LEFT + PANEL_WIDTH - 4 - RESTORE_WIDTH;
}
