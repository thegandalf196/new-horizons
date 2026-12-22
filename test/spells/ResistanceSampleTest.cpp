/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/spells/ResistanceSample.h"

TEST(ResistanceSampleTest, CachedSampleKeepsItsOriginalUnitsWhenAuraChangesProbability)
{
	const spells::ResistanceSample precise{500, spells::ResistanceSample::Scale::BasisPoints};
	EXPECT_TRUE(precise.resists(2220));
	EXPECT_TRUE(precise.resists(1000));
	EXPECT_FALSE(precise.resists(500));
	EXPECT_EQ(precise.maximum(), 10000);
	const spells::ResistanceSample legacy{5, spells::ResistanceSample::Scale::Percent};
	EXPECT_EQ(legacy.basisPoints(), 500);
	EXPECT_TRUE(legacy.resists(1000));
	EXPECT_FALSE(legacy.resists(500));
	EXPECT_EQ(legacy.maximum(), 100);
}
