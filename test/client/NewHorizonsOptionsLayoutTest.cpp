/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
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

TEST(NewHorizonsOptionsLayout, FogOfWarAndTournamentFitAboveTheFooter)
{
	EXPECT_LT(rowsBottom(2), FOOTER_LINE_Y);
	EXPECT_GT(rowsBottom(3), FOOTER_LINE_Y) << "another row needs a new layout";
}

TEST(NewHorizonsOptionsLayout, TheFooterStaysInsideThePanel)
{
	EXPECT_LT(FOOTER_LINE_Y + 3, FOOTER_ROW_Y);
	EXPECT_LT(FOOTER_ROW_Y + TOGGLE_HELP_Y + FOOTER_HELP, PANEL_BOTTOM);
	EXPECT_LT(FOOTER_ROW_Y + FOOTER_BOX_Y + CHECKBOX_HEIGHT, PANEL_BOTTOM);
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
