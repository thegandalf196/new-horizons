/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/battle/StormHeraldRangedPresentation.h"
#include <array>

TEST(StormHeraldRangedPresentation, HistoricalAndNativeShootingGroupsKeepTheirOwnPresentation)
{
	using namespace stormHeraldRangedPresentation;
	EXPECT_FALSE(fallbackPose(false, ECreatureAnimType::SHOOT_FRONT, 0, 7));
	EXPECT_FALSE(fallbackPose(true, ECreatureAnimType::SHOOT_FRONT, 7, 7));
	EXPECT_FALSE(fallbackPose(true, ECreatureAnimType::SHOOT_FRONT, 0, 0));
	EXPECT_FALSE(fallbackPose(true, ECreatureAnimType::HOLDING, 0, 7));
}

TEST(StormHeraldRangedPresentation, ConvertedAirUsesMatchingNativeDirectionalAttackPose)
{
	using namespace stormHeraldRangedPresentation;
	const std::array shoots{ECreatureAnimType::SHOOT_UP, ECreatureAnimType::SHOOT_FRONT, ECreatureAnimType::SHOOT_DOWN};
	const std::array attacks{ECreatureAnimType::ATTACK_UP, ECreatureAnimType::ATTACK_FRONT, ECreatureAnimType::ATTACK_DOWN};
	for(std::size_t direction = 0; direction < shoots.size(); ++direction)
	{
		const auto pose = fallbackPose(true, shoots[direction], 0, 8);
		ASSERT_TRUE(pose);
		EXPECT_EQ(pose->group, attacks[direction]);
		EXPECT_EQ(pose->climaxFrame, 3);
	}
}

TEST(StormHeraldRangedPresentation, ShortAttackGroupsEmitBeforeTheirFinalFrame)
{
	using namespace stormHeraldRangedPresentation;
	for(std::size_t frames = 1; frames <= 8; ++frames)
	{
		const auto pose = fallbackPose(true, ECreatureAnimType::SHOOT_FRONT, 0, frames);
		ASSERT_TRUE(pose);
		EXPECT_LT(pose->climaxFrame, frames);
		EXPECT_EQ(pose->climaxFrame, std::min<std::size_t>(3, frames - 1));
	}
}
