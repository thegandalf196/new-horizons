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
#include "../../lib/serializer/JsonDeserializer.h"
#include "../../lib/serializer/JsonSerializer.h"
#include "../../lib/spells/CSpell.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/PlayerMessageProcessor.h"
#include <cmath>
#include <numeric>

/// The rules of the small attribute scale on a real hero of a real match.
class SmallAttributesTest : public TinyMapGameTest
{
protected:
	bool asJsonMap = false;
	bool imprisoned = false;
	int tavernLevel = 0;

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}
	Services * gameServices() override { return LIBRARY; }
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		for(auto * hero : loaded->getObjects<CGHeroInstance>())
		{
			if(imprisoned)
				hero->ID = Obj::PRISON;
			if(asJsonMap)
				readAsFromJsonMap(*hero);
		}
		if(tavernLevel)
		{
			auto hero = std::make_shared<CGHeroInstance>(loaded->cb);
			hero->subID = HeroTypeID::decode("core:orrin");
			hero->exp = LIBRARY->heroh->reqExp(tavernLevel);
			if(asJsonMap)
				hero->level = tavernLevel; // what reading the experience leaves behind
			loaded->addToHeroPool(hero);
		}
	}
	/// Puts the hero through the reader of the map editor's format, which counts its levels.
	static void readAsFromJsonMap(CGHeroInstance & hero)
	{
		JsonNode written;
		JsonSerializer writer(nullptr, written);
		hero.CGObjectInstance::serializeJson(writer);
		JsonDeserializer reader(nullptr, written);
		hero.CGObjectInstance::serializeJson(reader);
	}
	static std::array<int, GameConstants::PRIMARY_SKILLS> own(const CGHeroInstance & hero)
	{
		return hero.getPrimaryGrowthView().value().base;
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

TEST_F(SmallAttributesTest, AHeroOfAJsonMapHasAPointForEachLevelToo)
{
	asJsonMap = true;
	const auto * hero = prepare("core:orrin", std::nullopt, PlayerColor::NEUTRAL, 12);
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->level, 12u);
	EXPECT_EQ(total(own(*hero)), 6 + 11);
	for(size_t i = 0; i < GameConstants::PRIMARY_SKILLS; ++i)
		EXPECT_GE(own(*hero)[i], hero->getPrimaryGrowthView()->profile.starting[i]);
}

TEST_F(SmallAttributesTest, APrisonerOfAJsonMapHasAPointForEachLevel)
{
	asJsonMap = imprisoned = true;
	const auto * hero = prepare("core:orrin", std::nullopt, PlayerColor::NEUTRAL, 12);
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->ID, Obj::PRISON);
	EXPECT_EQ(hero->level, 12u);
	EXPECT_EQ(total(own(*hero)), 6 + 11);
}

TEST_F(SmallAttributesTest, ATavernHeroWithExperienceHasAPointForEachLevel)
{
	asJsonMap = true;
	tavernLevel = 12;
	ASSERT_NE(prepare("core:solmyr"), nullptr);
	const auto * hero = map()->tryGetFromHeroPool(HeroTypeID(HeroTypeID::decode("core:orrin")));
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->level, 12u);
	EXPECT_EQ(total(own(*hero)), 6 + 11);
}

/// The levels of an owned hero's experience are taken when the match begins, by the ordinary rolls.
class PlacedExperienceTest : public SmallAttributesTest
{
protected:
	std::array<int, GameConstants::PRIMARY_SKILLS> attributesAfterStart(const char * type, int level, int evening)
	{
		TearDown();
		SetUp();
		auto * hero = prepare(type, std::nullopt, PlayerColor(0), level);
		EXPECT_NE(hero, nullptr);
		EXPECT_EQ(hero->level, 1u);
		EXPECT_EQ(total(own(*hero)), 6);
		GameHandlerTestServer server(gameState());
		CGameHandler handler(server, gameState());
		handler.randomizer->setSeed(77);
		for(int draw = 0; draw < evening; ++draw)
			handler.randomizer->getDefault().nextInt(0, 99);
		handler.expGiven(hero);
		EXPECT_EQ(static_cast<int>(hero->level), level) << "the choices of the levels wait, their attributes do not";
		return own(*hero);
	}
};

TEST_F(PlacedExperienceTest, AnOwnedHeroTakesThePointsOfItsLevelsAtTheStart)
{
	asJsonMap = true;
	const auto knight = attributesAfterStart("core:orrin", 12, 0);
	EXPECT_EQ(total(knight), 6 + 11);
	EXPECT_EQ(attributesAfterStart("core:orrin", 12, 9), knight) << "the same start gives the same hero";
	asJsonMap = false;
	EXPECT_EQ(attributesAfterStart("core:orrin", 12, 0), knight) << "the format of the map does not matter";
}

/// A map event, a script and the experience cheats all give experience through one function.
TEST_F(PlacedExperienceTest, GivenExperienceAndTheLevelCheatGiveAPointForEachLevel)
{
	auto * hero = prepare("core:orrin");
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState());
	CGameHandler handler(server, gameState());
	const auto needed = [](int level) { return LIBRARY->heroh->reqExp(level); };
	handler.giveExperience(hero, needed(6) - hero->exp);
	EXPECT_EQ(hero->level, 6u);
	EXPECT_EQ(total(own(*hero)), 6 + 5);
	gameState()->getStartInfo()->extraOptionsInfo.cheatsAllowed = true;
	handler.playerMessages->playerMessage(PlayerColor(0), "vcmilevel 4", hero->id);
	EXPECT_EQ(hero->level, 10u);
	EXPECT_EQ(total(own(*hero)), 6 + 9);
}

TEST_F(PlacedExperienceTest, ASpecialtyByLevelsCountsThem)
{
	asJsonMap = true;
	auto * hero = prepare("core:thane", std::nullopt, PlayerColor::NEUTRAL, 8);
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->level, 8u);
	EXPECT_EQ(total(own(*hero)), 6 + 7);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER), own(*hero)[PrimarySkill::SPELL_POWER] + 1);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), own(*hero)[PrimarySkill::KNOWLEDGE] + 1);
}

TEST_F(SmallAttributesTest, AttributesThatDoNotTravelAreThoseOfANewHeroOfTheLevel)
{
	auto * hero = prepare("core:orrin", std::array<uint8_t, 4>{9, 9, 9, 9});
	ASSERT_NE(hero, nullptr);
	hero->level = 12;
	GameRandomizer randomizer(*gameState());
	randomizer.setSeed(5);
	newHorizonsHeroes::resetPrimarySkillsToLevel(*hero, randomizer);
	EXPECT_EQ(hero->level, 12u);
	const auto first = own(*hero);
	EXPECT_EQ(total(first), 6 + 11);
	randomizer.getDefault().nextInt(0, 99);
	newHorizonsHeroes::resetPrimarySkillsToLevel(*hero, randomizer);
	EXPECT_EQ(own(*hero), first);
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

/// The points of a specialty by levels are no bonus of the hero, and its creatures receive them all the same.
TEST_F(PlacedExperienceTest, ASpecialtyByLevelsReachesTheCreatures)
{
	asJsonMap = true;
	auto * hero = prepare("core:terek", std::array<uint8_t, 4>{3, 2, 1, 1}, PlayerColor::NEUTRAL, 20);
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->level, 20);
	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), CreatureID(0), 10));
	const auto * stack = hero->getStackPtr(SlotID(0));
	const auto expectShared = [&](int byLevel)
	{
		const auto view = hero->getPrimaryGrowthView().value();
		EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::ATTACK), view.base[0] + byLevel);
		EXPECT_EQ(stack->getAttack(false), stack->getType()->getBaseMeleeAttack() + hero->getPrimSkillLevel(PrimarySkill::ATTACK));
		EXPECT_EQ(stack->getDefense(false), stack->getType()->getBaseDefense() + hero->getPrimSkillLevel(PrimarySkill::DEFENSE));
	};
	expectShared(2);
	for(int next = 0; next < 10; ++next)
		hero->levelUp({0, 0, 0, 0});
	expectShared(3);
}
