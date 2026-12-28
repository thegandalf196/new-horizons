/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/lobby/LobbyOptionsLayout.h"
#include "../../client/lobby/NewHorizonsOptionsLayout.h"

using namespace newHorizonsOptionsLayout;

namespace
{
constexpr int TINY_LINE = 13;
constexpr int CHECKBOX_HEIGHT = 23;

int rowsBottom(int oneLineToggles)
{
	return FIRST_ROW_Y + sliderRowHeight(LEADERSHIP_HELP) + sliderRowHeight(NEUTRAL_ARMY_HELP)
		+ sliderRowHeight(RECRUITMENT_GROWTH_HELP) + 3 * toggleRowHeight(TOGGLE_HELP) + oneLineToggles * toggleRowHeight(ONE_LINE_HELP);
}
}

TEST(NewHorizonsOptionsLayout, FogOfWarAndTournamentFitThePanel)
{
	EXPECT_LT(rowsBottom(2), PANEL_BOTTOM);
}

TEST(LobbyOptionsLayout, EveryRowFitsItsPlace)
{
	namespace window = lobbyOptionsLayout;
	const int tallestSlider = sliderRowHeight(std::max({LEADERSHIP_HELP, NEUTRAL_ARMY_HELP, RECRUITMENT_GROWTH_HELP}));
	EXPECT_LE(tallestSlider, window::SLIDER_PITCH);
	EXPECT_LE(toggleRowHeight(TOGGLE_HELP), window::TOGGLE_PITCH);
	EXPECT_LE(toggleRowHeight(TOGGLE_HELP), window::EXTRA_PITCH);
	EXPECT_LE(window::ROWS_TOP + 2 * window::SLIDER_PITCH + sliderRowHeight(RECRUITMENT_GROWTH_HELP), window::PANEL_BOTTOM);
	// A saved tournament adds a fifth line.
	EXPECT_LE(window::ROWS_TOP + 4 * window::TOGGLE_PITCH + toggleRowHeight(ONE_LINE_HELP), window::PANEL_BOTTOM);
	EXPECT_LE(window::ROWS_TOP + 2 * window::EXTRA_PITCH + toggleRowHeight(TOGGLE_HELP), window::PANEL_BOTTOM);
}

TEST(LobbyOptionsLayout, ColumnsTabsAndFooterStayInsideTheWindow)
{
	namespace window = lobbyOptionsLayout;
	constexpr int ROW_WIDTH = 308;
	EXPECT_LT(window::LEFT_COLUMN + ROW_WIDTH, window::RIGHT_COLUMN);
	EXPECT_LE(window::RIGHT_COLUMN + ROW_WIDTH, window::PANEL_LEFT + window::PANEL_WIDTH);
	EXPECT_LE(window::TAB_WIDTH, window::TAB_PITCH);
	EXPECT_LE(window::TAB_LEFT + 2 * window::TAB_PITCH + window::TAB_WIDTH, window::PANEL_LEFT + window::PANEL_WIDTH);
	EXPECT_LE(window::TAB_TOP + window::TAB_HEIGHT, window::PANEL_TOP);
	EXPECT_LT(window::PANEL_BOTTOM, window::FOOTER_TOP);
	EXPECT_LT(window::FOOTER_TOP + TOGGLE_HELP_Y + FOOTER_HELP, window::HEIGHT);
	EXPECT_GT(window::RESTORE_LEFT, (window::WIDTH + window::OK_WIDTH) / 2);
}

TEST(NewHorizonsOptionsLayout, HelpTextsKeepTheirLines)
{
	EXPECT_GE(LEADERSHIP_HELP, 3 * TINY_LINE);
	EXPECT_GE(NEUTRAL_ARMY_HELP, 3 * TINY_LINE);
	EXPECT_GE(RECRUITMENT_GROWTH_HELP, 2 * TINY_LINE);
	EXPECT_GE(TOGGLE_HELP, 2 * TINY_LINE);
	EXPECT_GE(ONE_LINE_HELP, TINY_LINE);
	EXPECT_GT(toggleRowHeight(TOGGLE_HELP), CHECKBOX_HEIGHT);
}
