/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicShotRainFixture.h"

namespace
{
class MagicShotRainTest : public MagicShotRainFixture {};

TEST_P(MagicShotRainTest, RainOfArrowsFromABearerIsATransferredMagicalHit)
{
	ASSERT_NO_FATAL_FAILURE(prepareRain());
	ASSERT_NO_FATAL_FAILURE(checkServerRain());
}

INSTANTIATE_TEST_SUITE_P(Immunity, MagicShotRainTest, ::testing::ValuesIn(magicShotRainGuards), magicShotRainGuardName);
}
