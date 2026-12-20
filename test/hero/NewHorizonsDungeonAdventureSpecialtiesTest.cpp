/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/entities/hero/NewHorizonsDungeonAdventureSpecialties.h"
#include "../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/rewardable/Reward.h"
using namespace newHorizonsHeroes;

class DungeonAdventureRewards : public TinyMapGameTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:damacon")), PlayerColor(0))
			.hero({10, 5, 0}, HeroTypeID(HeroTypeID::decode("core:arlach")), PlayerColor(0));
		startWithMap(std::move(builder));
	}
};

TEST_F(DungeonAdventureRewards, GoldSnifferOnlyAddsOriginalWeeklyRewardsAndRoundsGoldDownToTen)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NE(hero, nullptr);
	Rewardable::Reward reward;
	reward.resources[EGameResID::GOLD] = 1050;
	reward.resources[EGameResID::GEMS] = 4;
	for(const auto source : {Obj::WATER_WHEEL, Obj::MYSTICAL_GARDEN, Obj::WINDMILL})
	{
		const auto extra = goldSnifferBonus(reward.resources, hero, source);
		EXPECT_EQ(extra[EGameResID::GOLD], 260);
		EXPECT_EQ(extra[EGameResID::GEMS], 1);
	}
	for(const auto source : {Obj::RESOURCE, Obj::TREASURE_CHEST, Obj::MINE})
		EXPECT_TRUE(goldSnifferBonus(reward.resources, hero, source).empty());
	EXPECT_TRUE(goldSnifferBonus(reward.resources, hero, std::nullopt).empty());
	hero->level = 21;
	EXPECT_EQ(goldSnifferBonus(reward.resources, hero, Obj::WATER_WHEEL)[EGameResID::GOLD], 520);
	EXPECT_EQ(goldSnifferBonus(reward.resources, hero, Obj::WINDMILL)[EGameResID::GEMS], 3);
	EXPECT_EQ(reward.resources[EGameResID::GOLD], 1050);
}

TEST_F(DungeonAdventureRewards, SiegeSapperScalesAndCombinesWithPiercingBoltsAtTheSharedCap)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * hero = findHeroAt({10, 5, 0});
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(siegeSapperDefenseIgnorePercent(hero), 25);
	EXPECT_EQ(siegeSapperDefenseIgnorePercent(hero, 25), 50);
	EXPECT_EQ(siegeSapperStructuralDamagePercent(hero), 25);
	hero->level = 26;
	EXPECT_EQ(siegeSapperDefenseIgnorePercent(hero, 50), 75);
	EXPECT_EQ(siegeSapperStructuralDamagePercent(hero), 50);
	EXPECT_EQ(siegeSapperDefenseIgnorePercent(nullptr, 25), 25);
}
