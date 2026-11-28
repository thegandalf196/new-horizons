/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include <limits>

TEST(NewHorizonsCartEffects, ExpertSiegeMatchesAllNinePrototypeCoefficients)
{
	using namespace newHorizonsCartEffects;
	EXPECT_EQ(wagonBasisPoints(60), 3000);
	EXPECT_EQ(quiverLuck(60), 2);
	EXPECT_EQ(capacitorLimit(60), 6);
	EXPECT_EQ(hellforgeBasisPoints(60), 1600);
	EXPECT_EQ(reliquaryBasisPoints(60), 3000);
	EXPECT_EQ(obeliskBasisPoints(60), 3000);
	EXPECT_EQ(drumInitiative(60), 2);
	EXPECT_EQ(venomBasisPoints(60), 800);
	EXPECT_EQ(prismBasisPoints(60), 1600);
}

TEST(NewHorizonsCartEffects, HighSiegeRespectsDefenseConversionAndProtectionBounds)
{
	using namespace newHorizonsCartEffects;
	EXPECT_EQ(obeliskBasisPoints(340), 10000);
	EXPECT_EQ(obeliskBasisPoints(std::numeric_limits<int>::max()), 10000);
	EXPECT_EQ(reliquaryBasisPoints(340), 10000);
	EXPECT_EQ(reliquaryBasisPoints(std::numeric_limits<int>::max()), 10000);
	EXPECT_EQ(prismBasisPoints(850), 9500);
	EXPECT_EQ(prismBasisPoints(std::numeric_limits<int>::max()), 9500);
	EXPECT_EQ(wagonBasisPoints(-100), 1500);
	EXPECT_EQ(quiverLuck(-100), 1);
}

TEST(NewHorizonsCartEffects, FractionsFloorOnlyFinalResultAndDoNotOverflow)
{
	using namespace newHorizonsCartEffects;
	EXPECT_EQ(fraction(40, wagonBasisPoints(60)), 12);
	EXPECT_EQ(fraction(400, reliquaryBasisPoints(60)), 120);
	EXPECT_EQ(fraction(39, venomBasisPoints(60)), 3);
	EXPECT_EQ(fraction(0, 10000), 0);
	EXPECT_EQ(fraction(-1, 10000), 0);
	EXPECT_EQ(fraction(100, -1), 0);
	EXPECT_EQ(fraction(std::numeric_limits<int64_t>::max(), 10000), std::numeric_limits<int64_t>::max());
	EXPECT_EQ(fraction(std::numeric_limits<int64_t>::max(), 20000), std::numeric_limits<int64_t>::max());
}
