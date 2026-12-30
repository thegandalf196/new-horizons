/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/widgets/HeroChoiceMarkerLayout.h"

namespace heroChoiceMarkerLayoutTest
{

using namespace heroChoiceMarkerLayout;

namespace
{
const Point ARROW(13, 14);
const Point LIST_PORTRAIT(48, 32);
const Point WINDOW_PORTRAIT(58, 64);

std::array<int, 4> area(const Point & portrait, size_t count)
{
	const Rect result = clickArea(portrait, ARROW, count);
	return {result.x, result.y, result.w, result.h};
}
}

TEST(HeroChoiceMarkerLayout, OnlyTheArrowAndItsNumberAreClickable)
{
	EXPECT_EQ(area(LIST_PORTRAIT, 1), (std::array{25, 16, 23, 16}));
	EXPECT_EQ(area(WINDOW_PORTRAIT, 1), (std::array{35, 48, 23, 16}));
}

TEST(HeroChoiceMarkerLayout, TheFaceIsLeftToThePortrait)
{
	for(const auto & portrait : {LIST_PORTRAIT, WINDOW_PORTRAIT})
	{
		const auto clickable = clickArea(portrait, ARROW, 1);
		EXPECT_FALSE(clickable.isInside(portrait / 2));
		EXPECT_FALSE(clickable.isInside(Point(0, 0)));
		EXPECT_FALSE(clickable.isInside(Point(portrait.x - 1, 0)));
		EXPECT_FALSE(clickable.isInside(Point(0, portrait.y - 1)));
	}
}

TEST(HeroChoiceMarkerLayout, TheWholeArrowAndTheCornerAreInside)
{
	const auto clickable = clickArea(LIST_PORTRAIT, ARROW, 1);
	const auto arrow = arrowPosition(LIST_PORTRAIT, ARROW);
	EXPECT_TRUE(clickable.isInside(arrow));
	EXPECT_TRUE(clickable.isInside(arrow + ARROW - Point(1, 1)));
	EXPECT_TRUE(clickable.isInside(LIST_PORTRAIT - Point(1, 1)));
}

TEST(HeroChoiceMarkerLayout, ASecondDigitWidensTheArea)
{
	EXPECT_EQ(area(LIST_PORTRAIT, 9), area(LIST_PORTRAIT, 1));
	EXPECT_EQ(area(LIST_PORTRAIT, 10), (std::array{18, 16, 30, 16}));
}
}
