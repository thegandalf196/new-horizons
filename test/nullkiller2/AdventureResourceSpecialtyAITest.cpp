/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "nullkiller2/NullkillerTest.h"
#include "AI/Nullkiller2/Engine/AdventureSpecialtyRewards.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "AI/Nullkiller2/Engine/PriorityEvaluator.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGResource.h"
#include "lib/mapObjects/CRewardableObject.h"
#include <limits>

class AdventureResourceSpecialtyAI : public NullkillerTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		NullkillerTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:damacon")), PlayerColor(0))
			.hero({24, 24, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0))
			.resource({10, 10, 0}, GameResID::GOLD, 10);
		startWithMap(std::move(builder));
		specialist = findHeroAt({5, 5, 0});
		other = findHeroAt({24, 24, 0});
		ASSERT_TRUE(specialist && other);
		revealMap(PlayerColor(0));
		gateway = makeGateway(PlayerColor(0));
	}
	CGHeroInstance * specialist = nullptr;
	CGHeroInstance * other = nullptr;
	std::unique_ptr<NK2AI::AIGateway> gateway;
};

TEST_F(AdventureResourceSpecialtyAI, DamaconValuesOnlyTheSelectedWaterWheelBonusAboveTheExistingBase)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CRewardableObject wheel(gameState().get());
	wheel.ID = Obj::WATER_WHEEL;
	wheel.tempOwner = PlayerColor::NEUTRAL;
	wheel.configuration.selectMode = Rewardable::SELECT_FIRST;
	for(const auto amount : {1000, 500})
	{
		Rewardable::VisitInfo visit;
		visit.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
		visit.reward.resources[EGameResID::GOLD] = amount;
		wheel.configuration.info.push_back(visit);
	}
	specialist->level = 1;
	NK2AI::RewardEvaluator reward(gateway->nullkiller.get());
	EXPECT_EQ(reward.getGoldReward(&wheel, specialist), 1250);
	EXPECT_EQ(reward.getGoldReward(&wheel, other), 1000);
	specialist->level = 21;
	EXPECT_EQ(reward.getGoldReward(&wheel, specialist), 1500);
	const auto * pile = expectAt<CGResource>({10, 10, 0});
	ASSERT_NE(pile, nullptr);
	EXPECT_EQ(reward.getGoldReward(pile, specialist), 600);
	EXPECT_EQ(reward.getGoldReward(pile, other), 600);
}

TEST_F(AdventureResourceSpecialtyAI, CustomWaterWheelUsesAvailableRewardSelectionWithoutChangingTheQuote)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CRewardableObject wheel(gameState().get());
	wheel.ID = Obj::WATER_WHEEL;
	wheel.tempOwner = PlayerColor::NEUTRAL;
	for(const auto amount : {500, 1000, 0, 100000})
	{
		Rewardable::VisitInfo visit;
		visit.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
		visit.reward.resources[EGameResID::GOLD] = amount;
		if(amount == 100000)
			visit.limiter.heroLevel = 2;
		wheel.configuration.info.push_back(visit);
	}
	specialist->level = 1;
	ASSERT_EQ(wheel.getAvailableRewards(specialist, Rewardable::EEventType::EVENT_FIRST_VISIT).size(), 3);
	// Native per-reward bonuses are 120, 250 and 0. The unavailable high reward
	// contributes neither to the best choice nor to random probability mass.
	for(const auto [mode, expected] : std::vector<std::pair<Rewardable::ESelectMode, int>>{
		{Rewardable::SELECT_FIRST, 120}, {Rewardable::SELECT_PLAYER, 250},
		{Rewardable::SELECT_RANDOM, 123}, {Rewardable::SELECT_ALL, 370}})
	{
		SCOPED_TRACE(static_cast<int>(mode));
		wheel.configuration.selectMode = mode;
		NK2AI::RewardEvaluator evaluator(gateway->nullkiller.get());
		EXPECT_EQ(NK2AI::waterWheelSpecialtyReward(wheel, specialist), expected);
		EXPECT_EQ(evaluator.getGoldReward(&wheel, specialist), 1000 + expected);
		EXPECT_EQ(evaluator.getGoldReward(&wheel, specialist), 1000 + expected);
		EXPECT_EQ(evaluator.getGoldReward(&wheel, other), 1000);
		EXPECT_EQ(wheel.configuration.info.front().reward.resources[EGameResID::GOLD], 500);
		EXPECT_EQ(wheel.configuration.info[1].reward.resources[EGameResID::GOLD], 1000);
	}
	wheel.configuration.info.clear();
	EXPECT_EQ(NK2AI::waterWheelSpecialtyReward(wheel, specialist), 0);
}

TEST(AdventureResourceSpecialtyValue, LargeAuthoredRewardsSaturateTheirGoldValue)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	TResources resources;
	resources[EGameResID::MERCURY] = std::numeric_limits<int32_t>::max();
	resources[EGameResID::GOLD] = 10;
	EXPECT_EQ(NK2AI::getResourcesGoldReward(resources), std::numeric_limits<int32_t>::max());
}
