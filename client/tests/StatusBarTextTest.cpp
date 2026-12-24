/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../widgets/StatusBarText.h"
#include "../windows/SpellPointPresentation.h"

#include <gtest/gtest.h>

TEST(StatusBarTextTest, LinesNeverRunTogether)
{
	EXPECT_EQ(statusBarText::singleLine("Leadership: 1640\n\nThe hero's"), "Leadership: 1640 The hero's");
	EXPECT_EQ(statusBarText::singleLine("one \r\ntwo\n"), "one two");
	EXPECT_EQ(statusBarText::singleLine("\nplain text"), "plain text");
	EXPECT_EQ(statusBarText::singleLine(""), "");
}

TEST(StatusBarTextTest, HeadingIsTheFirstLineWithoutMarks)
{
	EXPECT_EQ(statusBarText::heading("{Leadership: 1640}\n\nThe hero's"), "Leadership: 1640");
	EXPECT_EQ(statusBarText::heading("Vision radius: 5 tiles."), "Vision radius: 5 tiles.");
	EXPECT_EQ(statusBarText::heading(""), "");
}

TEST(StatusBarTextTest, SpellPointsNameTheirNumbers)
{
	EXPECT_EQ(spellPointPresentation::hint(25, 40, 0), "Spell Points: 25 / 40");
	EXPECT_EQ(spellPointPresentation::hint(45, 40, 5), "Spell Points: 45 / 40  (+5 Buffer)");
}
