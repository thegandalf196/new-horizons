/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyH3MBuilder.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameConstants.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/HeroAttributeScale.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/entities/hero/NewHorizonsPrimaryGrowth.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/CSpell.h"
#include "../../server/CGameHandler.h"
#include <cmath>
#include <numeric>

/// The rules of the small attribute scale on a real hero of a real match.
class SmallAttributesTest : public TinyMapGameTest
{
protected:
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}
	CGHeroInstance * prepare(const char * hero, std::optional<std::array<uint8_t, 4>> attributes = std::nullopt,
		PlayerColor owner = PlayerColor(0), int level = 1)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).name("SmallAttributes").playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(hero)), owner)
			.heroExperience(LIBRARY->heroh->reqExp(level));
		if(attributes)
			builder.heroPrimary((*attributes)[0], (*attributes)[1], (*attributes)[2], (*attributes)[3]);
		startWithMap(std::move(builder));
		return findHeroAt({5, 5, 0});
	}
	static int total(const std::array<int, GameConstants::PRIMARY_SKILLS> & points)
	{
		return std::accumulate(points.begin(), points.end(), 0);
	}
	/// What a window shows as the odds of the next level is what 10,000 matches draw.
	void expectRollsFollowShownChances(const CGHeroInstance & hero)
	{
		constexpr int ROLLS = 10000;
		const auto chances = newHorizonsHeroes::levelAttributeChances(hero);
		ASSERT_GT(total(chances), 0);
		GameRandomizer randomizer(*gameState());
		std::array<int, GameConstants::PRIMARY_SKILLS> counted{};
		for(int seed = 0; seed < ROLLS; ++seed)
		{
			randomizer.setSeed(seed);
			const auto gains = randomizer.rollPrimarySkillsForLevelup(&hero);
			ASSERT_EQ(total(gains), 1);
			for(size_t i = 0; i < counted.size(); ++i)
				counted[i] += gains[i];
		}
		for(size_t i = 0; i < counted.size(); ++i)
			EXPECT_NEAR(100.0 * counted[i] / ROLLS, 100.0 * chances[i] / total(chances), 2.0) << "attribute " << i;
	}
};

/// A match of the original rules, where heroes have no class profile.
class OriginalAttributesTest : public SmallAttributesTest
{
protected:
	void mapLoaded(CMap * map) override
	{
		SmallAttributesTest::mapLoaded(map);
		for(const auto option : {EGameSettings::COMBAT_HERO_COMMANDS, EGameSettings::MAGIC_NEW_HORIZONS,
			EGameSettings::HEROES_NEW_HORIZONS, EGameSettings::HEROES_NEW_HORIZONS_PERKS})
			map->overrideGameSetting(option, JsonNode());
	}
};

TEST_F(SmallAttributesTest, TheShownChancesOfALevelAreTheOnesItDrawsFrom)
{
	const auto * hero = prepare("core:solmyr");
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(newHorizonsHeroes::levelAttributeChances(*hero), (std::array<int, GameConstants::PRIMARY_SKILLS>{5, 5, 45, 45}));
	expectRollsFollowShownChances(*hero);
}

TEST_F(OriginalAttributesTest, AHeroWithoutAProfileShowsTheRowOfItsLevel)
{
	auto * hero = prepare("core:solmyr");
	ASSERT_NE(hero, nullptr);
	ASSERT_FALSE(hero->usesPrimaryGrowth());
	const auto expectRow = [hero](const std::vector<int> & row)
	{
		const auto chances = newHorizonsHeroes::levelAttributeChances(*hero);
		EXPECT_EQ(std::vector<int>(chances.begin(), chances.end()), row);
	};
	expectRow(hero->getHeroClass()->primarySkillLowLevel);
	expectRollsFollowShownChances(*hero);
	hero->level = GameConstants::HERO_HIGH_LEVEL;
	expectRow(hero->getHeroClass()->primarySkillHighLevel);
	expectRollsFollowShownChances(*hero);
}

TEST_F(SmallAttributesTest, TheLevelPointDoesNotDependOnWhatHappenedBefore)
{
	const auto * hero = prepare("core:solmyr");
	ASSERT_NE(hero, nullptr);
	GameRandomizer first(*gameState());
	first.setSeed(1);
	const auto expected = first.rollPrimarySkillsForLevelup(hero);
	EXPECT_EQ(total(expected), 1);
	for(int draws = 1; draws < 40; ++draws)
	{
		GameRandomizer other(*gameState());
		other.setSeed(1);
		for(int draw = 0; draw < draws; ++draw)
			other.getDefault().nextInt(0, 99); // battles, visits and offers of another evening
		EXPECT_EQ(other.rollPrimarySkillsForLevelup(hero), expected);
	}
}

TEST_F(SmallAttributesTest, AHeroCreatedAboveLevelOneHasAPointForEachLevel)
{
	// An owned hero takes its levels with choices during the first turn; an unowned one has them at once.
	const auto * hero = prepare("core:solmyr", std::nullopt, PlayerColor::NEUTRAL, 9);
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->level, 9u);
	const auto view = hero->getPrimaryGrowthView();
	ASSERT_TRUE(view);
	EXPECT_EQ(total(view->profile.growth), 100);
	EXPECT_EQ(total(view->base), total(view->profile.starting) + 8);
}

TEST_F(SmallAttributesTest, APointIsRatedAtTwentyAndGivesTenMana)
{
	const auto * hero = prepare("core:orrin", std::array<uint8_t, 4>{2, 2, 3, 4});
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(heroAttributes::rating(*hero, PrimarySkill::SPELL_POWER), 60);
	EXPECT_EQ(hero->getEffectPower(nullptr), 60);
	EXPECT_EQ(hero->manaLimit(), 40);
	EXPECT_EQ(hero->manaRegain(), 4);
}

TEST_F(SmallAttributesTest, VisionsReachTwoTilesForEachPointOfSpellPowerAndAtLeastThree)
{
	auto * hero = prepare("core:orrin", std::array<uint8_t, 4>{2, 2, 5, 1});
	ASSERT_NE(hero, nullptr);
	hero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::VISIONS, BonusSource::OTHER, 1,
		BonusSourceID(), BonusCustomSubtype::visionsHeroes));
	CGObjectInstance target(gameState().get());
	const auto seen = [&](int distance)
	{
		target.setAnchorPos(hero->visitablePos() + int3(distance, 0, 0));
		return hero->hasVisions(&target, BonusCustomSubtype::visionsHeroes);
	};
	EXPECT_TRUE(seen(9));
	EXPECT_FALSE(seen(10));
	hero->setPrimarySkill(PrimarySkill::SPELL_POWER, 0, ChangeValueMode::ABSOLUTE);
	EXPECT_TRUE(seen(2));
	EXPECT_FALSE(seen(3));
}

TEST_F(SmallAttributesTest, StoneboundMagicAndTheMagicEstimateReadAPointAsTwenty)
{
	auto * hero = prepare("core:solmyr", std::array<uint8_t, 4>{2, 2, 2, 4});
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(newHorizonsElementalAttunement::stoneboundReductionBasisPoints(*hero), 1000);
	ASSERT_TRUE(hero->hasSpellbook());
	hero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
	hero->initializeSpellPoints(hero->manaLimit(), 0);
	EXPECT_NEAR(hero->getMagicStrength(), std::sqrt(1.4 * 1.2), 1e-9);
	hero->setPrimarySkill(PrimarySkill::SPELL_POWER, 4, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(newHorizonsElementalAttunement::stoneboundReductionBasisPoints(*hero), 1500);
}

TEST_F(SmallAttributesTest, WithoutKnowledgeThereIsNoManaAndWithoutSpellPowerNoPower)
{
	auto * hero = prepare("core:orrin", std::array<uint8_t, 4>{2, 2, 0, 0});
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), 0);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER), 0);
	EXPECT_EQ(hero->manaLimit(), 0);
	EXPECT_EQ(hero->manaRegain(), 0);
	EXPECT_EQ(hero->getEffectPower(nullptr), 0);
	EXPECT_EQ(hero->getEnchantPower(SpellID(SpellID::HASTE).toSpell()), 1) << "a timed spell still lasts a round";
}
