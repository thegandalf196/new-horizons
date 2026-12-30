/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/adventureMap/InfoBarLayout.h"

namespace infoBarLayoutTest
{

using namespace infoBarLayout;

namespace
{
constexpr int PICTURE_WIDTH = 176;
constexpr int NAME_LEFT = 66;
constexpr int STATS_BOTTOM = 67;
constexpr int ARMY_TOP = 73;

bool overlap(const Rect & a, const Rect & b)
{
	return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}
}

TEST(InfoBarLayout, TheBoxGrowsOnlyForAReadoutAndWithRoom)
{
	EXPECT_EQ(experiencePlace(true, true), Experience::OWN_ROW);
	EXPECT_EQ(experiencePlace(true, false), Experience::IN_STOCK_BOX);
	EXPECT_EQ(experiencePlace(false, true), Experience::HIDDEN);
	EXPECT_EQ(experiencePlace(false, false), Experience::HIDDEN);
}

TEST(InfoBarLayout, TheOwnRowStandsBetweenHeaderAndArmy)
{
	for(const auto & part : {OWN_ROW.bar, OWN_ROW.barHelp, OWN_ROW.level})
	{
		EXPECT_GE(part.y, HEADER_HEIGHT);
		EXPECT_LE(part.bottom(), ARMY_TOP + ROW_HEIGHT);
		EXPECT_GE(part.x, 0);
		EXPECT_LE(part.right(), PICTURE_WIDTH);
	}
	EXPECT_FALSE(overlap(OWN_ROW.level, OWN_ROW.bar));
}

TEST(InfoBarLayout, TheStockBoxKeepsStatsArmyAndNameFree)
{
	EXPECT_GE(IN_STOCK_BOX.bar.y, STATS_BOTTOM);
	EXPECT_LE(IN_STOCK_BOX.bar.bottom(), ARMY_TOP);
	EXPECT_LE(NAME_LEFT + NAME_WIDTH, IN_STOCK_BOX.level.x);
	EXPECT_FALSE(overlap(IN_STOCK_BOX.level, IN_STOCK_BOX.bar));
}

TEST(InfoBarLayout, TheGrownFrameEndsWhereTheStockArmyBegins)
{
	const Rect source = grownFrameSource();
	// Drawn ROW_HEIGHT above the stock frame, it covers that frame down to the end of the header.
	EXPECT_EQ(source.h - ROW_HEIGHT, PICTURE_ON_FRAME.y + HEADER_HEIGHT);
	EXPECT_EQ(source.right(), 800);
}
}
