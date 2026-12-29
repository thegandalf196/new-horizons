/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyH3MBuilder.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameConstants.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/HeroAttributeScale.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/CSpell.h"
#include "../../server/CGameHandler.h"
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
};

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
