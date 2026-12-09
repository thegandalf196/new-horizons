/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/battle/SupportMachineArt.h"

using namespace battleCountLayout;

namespace
{
// Hex centres as BattleFieldController::hexPositionLocal places them: 44 px per column,
// 42 px per row, odd rows shifted by half a hex.
Point hexCenter(int column, int row)
{
	return Point(14 + (row % 2 == 0 ? 22 : 0) + 44 * column + 22, 86 + 42 * row + 26);
}

// Everything a stack draws around its amount box: the shield bar 7 px above, the box
// itself (11 px, one spare) and the Leadership badge 1 px below it (9 px).
Rect countFootprint(const Point & boxOrigin)
{
	return Rect(boxOrigin.x, boxOrigin.y - 7, 30, 7 + 12 + 1 + 9);
}

bool overlaps(const Rect & a, const Rect & b)
{
	return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
}

TEST(BattleCountLayout, MarkerBadgeSitsInsideItsOwnHex)
{
	const Point center = hexCenter(5, 4);
	const Rect badge = markerBadge(center);
	EXPECT_EQ(badge.x, center.x - 15);
	EXPECT_EQ(badge.y, center.y + 1);
	EXPECT_EQ(badge.w, 30);
	EXPECT_EQ(badge.h, 15);
	// Within the 44 px column and well above the next row's centre.
	EXPECT_GE(badge.x, center.x - 22);
	EXPECT_LE(badge.x + badge.w, center.x + 22);
	EXPECT_LT(badge.y + badge.h, center.y + 21);
}

TEST(BattleCountLayout, NoNeighbouringAmountBoxCanReachAMarkerBadge)
{
	// Other stacks draw their box inside their own hex or in a free front hex. The
	// machine's hex is neither, so every other hex and every placement must stay clear.
	for(const int machineRow : {3, 4})
	{
		const int machineColumn = 6;
		const Rect badge = markerBadge(hexCenter(machineColumn, machineRow));
		for(int row = machineRow - 2; row <= machineRow + 2; ++row)
			for(int column = machineColumn - 3; column <= machineColumn + 3; ++column)
			{
				if(row == machineRow && column == machineColumn)
					continue;
				for(const Point & offset : {INSIDE_OFFSET, OUTSIDE_RIGHT_OFFSET, OUTSIDE_LEFT_OFFSET})
					EXPECT_FALSE(overlaps(badge, countFootprint(hexCenter(column, row) + offset)))
						<< "machine row " << machineRow << ", box hex " << column << "," << row
						<< ", offset " << offset.x << "," << offset.y;
			}
	}
}
