/*
 * NewHorizonsRewardSkillFilterTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "HistoricalOrderFixture.h"

#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/entities/hero/CHeroClass.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/json/JsonRandom.h"
#include "../../../lib/mapObjects/CRewardableObject.h"
#include "../../../lib/modding/ModScope.h"
#include "../../../lib/rewardable/Info.h"
#include "../../../lib/rewardable/Limiter.h"
#include "../../../lib/rewardable/Reward.h"

namespace
{
class SkillRewardObject : public CRewardableObject
{
public:
	using CRewardableObject::CRewardableObject;
	using Rewardable::Interface::grantRewardBeforeLevelup;
	using Rewardable::Interface::getAvailableRewards;
};

SecondarySkill canonical(const char * identity)
{
	return SecondarySkill(SecondarySkill::decode(identity));
}

JsonNode authoredSecondary(const char * identity)
{
	JsonNode value;
	value[identity].Integer() = 1;
	value.setModScope(ModScope::scopeBuiltin());
	return value;
}

JsonNode authoredLibraryDiplomacy(int rank)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsPrimaryRewards"));
	rules.setModScope(GameConstants::NEW_HORIZONS_MOD_SCOPE);
	return rules["objects"]["core:libraryOfEnlightenment"]["types"]["libraryOfEnlightenment"]
		["rewards"].Vector().at(0)["limiter"]["anyOf"].Vector().at(rank)["secondary"];
}

}

class NewHorizonsRewardSkillFilterTest : public HeroCommandFixture
{
protected:
	bool usePreQuartermasterRoster = false;

	void mapLoaded(CMap * loaded) override
	{
		if(!usePreQuartermasterRoster)
		{
			HeroCommandFixture::mapLoaded(loaded);
			return;
		}

		TinyMapGameTest::mapLoaded(loaded);
		const JsonNode combat(JsonPath::builtin("config/newHorizonsCombatV3"));
		historicalOrderTest::install(*loaded, combat["combat"]["heroCommands"]);
		loaded->allowedAbilities.insert(canonical("new-horizons:quartermaster"));
	}

	void startNewHorizons()
	{
		startGame();
		ASSERT_TRUE(newHorizonsHeroes::usesRules(gameState()->getHeroDevelopmentRules()));
	}

	void startNewHorizonsAsAlchemist()
	{
		// Thane's authored class is now Wizard. Resolve a real Alchemist before
		// map initialization captures class growth, starting skills and perk rules.
		const HeroTypeID actor(HeroTypeID::decode("core:piquedram"));
		ASSERT_GE(actor.getNum(), 0);
		const auto * prototype = actor.toHeroType();
		ASSERT_NE(prototype, nullptr);
		ASSERT_NE(prototype->heroClass, nullptr);
		ASSERT_EQ(prototype->heroClass->getJsonKey(), "core:alchemist");
		const auto rules = newHorizonsHeroes::resolveHeroRules(
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")), prototype->heroClass->getId());
		ASSERT_EQ(newHorizonsHeroes::skillOfferWeight(rules, canonical("new-horizons:wisdom")).value_or(-1), 0);
		ASSERT_GT(newHorizonsHeroes::skillOfferWeight(rules, canonical("new-horizons:lightMagic")).value_or(0), 0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false)
			.playerActive(PlayerColor(0))
			.playerActive(PlayerColor(1))
			.hero({5, 5, 0}, actor, PlayerColor(0))
			.heroGarrison({{CreatureID(0), 1}})
			.hero({7, 7, 0}, HeroTypeID(1), PlayerColor(1))
			.heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(builder));

		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		ASSERT_NE(attackerSideHero, nullptr);
		ASSERT_EQ(attackerSideHero->getHeroType()->getJsonKey(), "core:piquedram");
		ASSERT_EQ(attackerSideHero->getHeroClass()->getJsonKey(), "core:alchemist");
		ASSERT_EQ(newHorizonsHeroes::skillOfferWeight(attackerSideHero->getPrimaryGrowthRules(),
			canonical("new-horizons:wisdom")).value_or(-1), 0);
		ASSERT_GT(newHorizonsHeroes::skillOfferWeight(attackerSideHero->getPrimaryGrowthRules(),
			canonical("new-horizons:lightMagic")).value_or(0), 0);
	}
};

TEST_F(NewHorizonsRewardSkillFilterTest, AuthoredLeadershipRewardUsesCanonicalDiscipline)
{
	startNewHorizons();
	GameRandomizer randomizer(*gameState());
	JsonRandom loader(gameState().get(), randomizer);

	const auto decoded = loader.loadSecondaries(authoredSecondary("core:leadership"), {});
	ASSERT_EQ(decoded.size(), 1u);
	EXPECT_EQ(decoded.begin()->first, canonical("new-horizons:discipline"));
	EXPECT_NE(decoded.begin()->first, SecondarySkill::LEADERSHIP);
}

TEST_F(NewHorizonsRewardSkillFilterTest, RetiredPerkSkillIsSkippedFromAuthoredRewards)
{
	startNewHorizons();
	GameRandomizer randomizer(*gameState());
	JsonRandom loader(gameState().get(), randomizer);

	const auto decoded = loader.loadSecondaries(authoredSecondary("core:mysticism"), {});
	EXPECT_TRUE(decoded.empty());

	JsonNode choices;
	choices.Vector().emplace_back(std::string("core:mysticism"));
	choices.setModScope(ModScope::scopeBuiltin());
	EXPECT_TRUE(loader.loadSecondaries(choices, {}).empty());
}

TEST_F(NewHorizonsRewardSkillFilterTest, RandomSecondaryRewardsNeverExposeRetiredLegacySkills)
{
	startNewHorizons();
	GameRandomizer randomizer(*gameState());
	JsonRandom loader(gameState().get(), randomizer);
	JsonNode randomChoice(JsonMap{});

	for(int i = 0; i < 256; ++i)
	{
		const auto selected = loader.loadSecondary(randomChoice, {});
		ASSERT_NE(selected, SecondarySkill::NONE);
		EXPECT_NE(selected, SecondarySkill::LEADERSHIP);
		EXPECT_NE(selected, SecondarySkill::MYSTICISM);
	}
}

TEST_F(NewHorizonsRewardSkillFilterTest, RewardPresentationAndLimitersNormalizeLegacyIdentity)
{
	startNewHorizons();
	const auto discipline = canonical("new-horizons:discipline");
	attackerSideHero->setSecSkillLevel(discipline, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);

	Rewardable::Reward reward;
	reward.secondary[SecondarySkill::LEADERSHIP] = 1;
	std::vector<Component> components;
	reward.loadComponents(components, attackerSideHero);
	ASSERT_EQ(components.size(), 1u);
	EXPECT_EQ(components.front().type, ComponentType::SEC_SKILL);
	EXPECT_EQ(components.front().subType.as<SecondarySkill>(), discipline);

	Rewardable::Limiter limiter;
	limiter.secondary[SecondarySkill::LEADERSHIP] = 1;
	EXPECT_TRUE(limiter.heroAllowed(attackerSideHero));

	Rewardable::Limiter retired;
	retired.secondary[SecondarySkill::MYSTICISM] = 1;
	EXPECT_FALSE(retired.heroAllowed(attackerSideHero));
}

TEST_F(NewHorizonsRewardSkillFilterTest, ZeroWeightTeacherRewardIsFilteredAndFallbackMessagesRemainAvailable)
{
	startNewHorizonsAsAlchemist();
	const auto wisdom = canonical("new-horizons:wisdom");
	ASSERT_TRUE(attackerSideHero->canLearnSkill());
	EXPECT_FALSE(attackerSideHero->canLearnSkill(wisdom));

	SkillRewardObject object(gameState().get());
	Rewardable::VisitInfo teacherReward;
	teacherReward.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	teacherReward.reward.secondary[wisdom] = 1;
	object.configuration.info.push_back(teacherReward);

	Rewardable::VisitInfo scholarFallback;
	scholarFallback.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	scholarFallback.reward.primary[static_cast<size_t>(PrimarySkill::ATTACK)] = 1;
	object.configuration.info.push_back(scholarFallback);

	Rewardable::VisitInfo witchHutExplanation;
	witchHutExplanation.visitType = Rewardable::EEventType::EVENT_NOT_AVAILABLE;
	object.configuration.info.push_back(witchHutExplanation);

	EXPECT_EQ(object.getAvailableRewards(attackerSideHero, Rewardable::EEventType::EVENT_FIRST_VISIT),
		(std::vector<ui32>{1}));
	EXPECT_EQ(object.getAvailableRewards(attackerSideHero, Rewardable::EEventType::EVENT_NOT_AVAILABLE),
		(std::vector<ui32>{2}));
}

TEST_F(NewHorizonsRewardSkillFilterTest, MixedRewardWithForbiddenSkillRemainsAvailable)
{
	startNewHorizonsAsAlchemist();
	const auto wisdom = canonical("new-horizons:wisdom");
	ASSERT_FALSE(attackerSideHero->canLearnSkill(wisdom));

	SkillRewardObject object(gameState().get());
	Rewardable::VisitInfo mixedReward;
	mixedReward.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	mixedReward.reward.resources[GameResID::GOLD] = 100;
	mixedReward.reward.secondary[wisdom] = 1;
	object.configuration.info.push_back(mixedReward);

	EXPECT_EQ(object.getAvailableRewards(attackerSideHero, Rewardable::EEventType::EVENT_FIRST_VISIT),
		(std::vector<ui32>{0}));
}

TEST_F(NewHorizonsRewardSkillFilterTest, PureTeacherRewardRemainsAvailableWhenAnySkillIsLearnable)
{
	startNewHorizonsAsAlchemist();
	const auto wisdom = canonical("new-horizons:wisdom");
	const auto lightMagic = canonical("new-horizons:lightMagic");
	ASSERT_FALSE(attackerSideHero->canLearnSkill(wisdom));
	ASSERT_TRUE(attackerSideHero->canLearnSkill(lightMagic));

	SkillRewardObject object(gameState().get());
	Rewardable::VisitInfo teacherReward;
	teacherReward.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	teacherReward.reward.secondary[wisdom] = 1;
	teacherReward.reward.secondary[lightMagic] = 1;
	object.configuration.info.push_back(teacherReward);

	EXPECT_EQ(object.getAvailableRewards(attackerSideHero, Rewardable::EEventType::EVENT_FIRST_VISIT),
		(std::vector<ui32>{0}));
}

TEST_F(NewHorizonsRewardSkillFilterTest, NegativeSkillAdjustmentKeepsTeacherRewardAvailable)
{
	startNewHorizonsAsAlchemist();
	const auto wisdom = canonical("new-horizons:wisdom");
	const auto discipline = canonical("new-horizons:discipline");
	ASSERT_FALSE(attackerSideHero->canLearnSkill(wisdom));
	attackerSideHero->setSecSkillLevel(discipline, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);

	SkillRewardObject object(gameState().get());
	Rewardable::VisitInfo teacherReward;
	teacherReward.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	teacherReward.reward.secondary[wisdom] = 1;
	teacherReward.reward.secondary[discipline] = -1;
	object.configuration.info.push_back(teacherReward);

	EXPECT_EQ(object.getAvailableRewards(attackerSideHero, Rewardable::EEventType::EVENT_FIRST_VISIT),
		(std::vector<ui32>{0}));
	object.grantRewardBeforeLevelup(*gameHandler, teacherReward, attackerSideHero);
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(wisdom), MasteryLevel::NONE);
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(discipline), MasteryLevel::NONE);
}

TEST_F(NewHorizonsRewardSkillFilterTest, IncompleteCurrentClassWeightsAreRejectedBeforePublication)
{
	ASSERT_NO_FATAL_FAILURE(startNewHorizonsAsAlchemist());
	const auto lightMagic = canonical("new-horizons:lightMagic");
	const auto original = attackerSideHero->getPrimaryGrowthRules();
	auto rules = original;
	ASSERT_EQ(rules["skillOfferWeights"].Struct().erase(SecondarySkill::encode(lightMagic.getNum())), 1u);
	ASSERT_FALSE(newHorizonsHeroes::skillOfferWeight(rules, lightMagic));
	try
	{
		attackerSideHero->replaceCapturedPrimaryGrowthRules(rules);
		FAIL() << "Current captures require a complete skill offer table";
	}
	catch(const std::runtime_error & error)
	{
		EXPECT_STREQ(error.what(), "Invalid New Horizons perk rules: complete policy-specific skill offer table required");
	}
	EXPECT_EQ(attackerSideHero->getPrimaryGrowthRules(), original);
}

TEST_F(NewHorizonsRewardSkillFilterTest, MissingClassWeightCannotBeLearnedFromPureTeacherReward)
{
	// An admitted older table has no Quartermaster row, even when the map allows this skill.
	usePreQuartermasterRoster = true;
	ASSERT_NO_FATAL_FAILURE(startNewHorizonsAsAlchemist());
	const auto quartermaster = canonical("new-horizons:quartermaster");
	const auto & rules = attackerSideHero->getPrimaryGrowthRules();
	ASSERT_EQ(rules["skillOfferWeights"].Struct().size(), 31u);
	ASSERT_TRUE(gameState()->isAllowed(quartermaster));
	ASSERT_EQ(attackerSideHero->getSecSkillLevel(quartermaster), MasteryLevel::NONE);
	ASSERT_FALSE(newHorizonsHeroes::isExcludedSkill(rules, quartermaster));
	ASSERT_FALSE(newHorizonsHeroes::skillOfferWeight(attackerSideHero->getPrimaryGrowthRules(), quartermaster));
	ASSERT_TRUE(attackerSideHero->canLearnSkill());
	EXPECT_FALSE(attackerSideHero->canLearnSkill(quartermaster));

	SkillRewardObject object(gameState().get());
	Rewardable::VisitInfo teacherReward;
	teacherReward.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	teacherReward.reward.secondary[quartermaster] = 1;
	object.configuration.info.push_back(teacherReward);

	EXPECT_TRUE(object.getAvailableRewards(attackerSideHero, Rewardable::EEventType::EVENT_FIRST_VISIT).empty());
	object.grantRewardBeforeLevelup(*gameHandler, teacherReward, attackerSideHero);
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(quartermaster), MasteryLevel::NONE);
}

TEST_F(NewHorizonsRewardSkillFilterTest, ExistingZeroWeightSkillCannotBeAdvancedByTeacher)
{
	startNewHorizonsAsAlchemist();
	const auto wisdom = canonical("new-horizons:wisdom");
	attackerSideHero->setSecSkillLevel(wisdom, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(attackerSideHero->getSecSkillLevel(wisdom), MasteryLevel::BASIC);
	ASSERT_FALSE(newHorizonsHeroes::skillOfferWeight(
		attackerSideHero->getPrimaryGrowthRules(), wisdom).value_or(0) > 0);

	SkillRewardObject object(gameState().get());
	Rewardable::VisitInfo teacherReward;
	teacherReward.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	teacherReward.reward.secondary[wisdom] = 1;
	object.configuration.info.push_back(teacherReward);

	EXPECT_TRUE(object.getAvailableRewards(attackerSideHero,
		Rewardable::EEventType::EVENT_FIRST_VISIT).empty());
	object.grantRewardBeforeLevelup(*gameHandler, teacherReward, attackerSideHero);
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(wisdom), MasteryLevel::BASIC);
}

TEST_F(NewHorizonsRewardSkillFilterTest, EligibleTeacherAdvancementBypassesMissingPerkRequirement)
{
	startNewHorizonsAsAlchemist();
	const auto lightMagic = canonical("new-horizons:lightMagic");
	attackerSideHero->setSecSkillLevel(lightMagic, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(attackerSideHero->getSecSkillLevel(lightMagic), MasteryLevel::BASIC);
	ASSERT_GT(newHorizonsHeroes::skillOfferWeight(
		attackerSideHero->getPrimaryGrowthRules(), lightMagic).value_or(0), 0);
	ASSERT_FALSE(attackerSideHero->getPerkState().canAdvanceSkillNormally(
		"new-horizons:lightMagic", MasteryLevel::BASIC));

	SkillRewardObject object(gameState().get());
	Rewardable::VisitInfo teacherReward;
	teacherReward.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	teacherReward.reward.secondary[lightMagic] = 1;
	object.configuration.info.push_back(teacherReward);

	EXPECT_EQ(object.getAvailableRewards(attackerSideHero,
		Rewardable::EEventType::EVENT_FIRST_VISIT), (std::vector<ui32>{0}));
	object.grantRewardBeforeLevelup(*gameHandler, teacherReward, attackerSideHero);
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(lightMagic), MasteryLevel::ADVANCED);
}

TEST_F(NewHorizonsRewardSkillFilterTest, ConfiguredRewardStoresCanonicalIdentity)
{
	startNewHorizons();
	GameRandomizer randomizer(*gameState());
	JsonNode object;
	object["rewards"].Vector().resize(1);
	object["rewards"].Vector().front()["secondary"]["core:leadership"].Integer() = 1;
	object.setModScope(ModScope::scopeBuiltin());

	Rewardable::Info info;
	info.init(object, "newHorizonsRewardSkillFilter");
	Rewardable::Configuration configured;
	ASSERT_NO_THROW(info.configureObject(configured, randomizer, gameState().get()));
	ASSERT_EQ(configured.info.size(), 1u);
	ASSERT_EQ(configured.info.front().reward.secondary.size(), 1u);
	EXPECT_EQ(configured.info.front().reward.secondary.begin()->first,
		canonical("new-horizons:discipline"));
}

class LegacyRewardSkillFilterTest : public HeroCommandFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		useCommands = false;
		HeroCommandFixture::mapLoaded(map);
		// Legacy development must not inherit current weighted perk capture or
		// rating capabilities from module defaults after hero rules are removed.
		JsonNode legacy;
		legacy.setOverrideFlag(true);
		for(const auto setting : {EGameSettings::HEROES_NEW_HORIZONS,
			EGameSettings::HEROES_NEW_HORIZONS_PERKS, EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES})
			map->overrideGameSetting(setting, legacy);
	}
};

TEST_F(LegacyRewardSkillFilterTest, LegacyModeRetainsAuthoredCoreSkills)
{
	startGame();
	ASSERT_FALSE(newHorizonsHeroes::usesRules(gameState()->getHeroDevelopmentRules()));
	ASSERT_TRUE(gameState()->getHeroPerkRules().isNull());
	ASSERT_TRUE(gameState()->getHeroCapabilityRules().isNull());
	GameRandomizer randomizer(*gameState());
	JsonRandom loader(gameState().get(), randomizer);

	const auto leadership = loader.loadSecondaries(authoredSecondary("core:leadership"), {});
	ASSERT_EQ(leadership.size(), 1u);
	EXPECT_EQ(leadership.begin()->first, SecondarySkill::LEADERSHIP);

	const auto mysticism = loader.loadSecondaries(authoredSecondary("core:mysticism"), {});
	ASSERT_EQ(mysticism.size(), 1u);
	EXPECT_EQ(mysticism.begin()->first, SecondarySkill::MYSTICISM);
}

TEST_F(NewHorizonsRewardSkillFilterTest, ModuleScopedLibraryDiplomacyRequirementsAreNotDropped)
{
	startNewHorizons();
	GameRandomizer randomizer(*gameState());
	JsonRandom loader(gameState().get(), randomizer);
	const auto diplomacy = canonical("new-horizons:diplomacy");
	for(int rank = 1; rank <= 3; ++rank)
	{
		const auto authored = authoredLibraryDiplomacy(rank);
		ASSERT_EQ(authored.Struct().size(), 1u);
		EXPECT_EQ(authored.Struct().begin()->second.getModScope(), GameConstants::NEW_HORIZONS_MOD_SCOPE);
		const auto decoded = loader.loadSecondaries(authored, {});
		ASSERT_EQ(decoded.size(), 1u);
		EXPECT_EQ(decoded.begin()->first, diplomacy);
		EXPECT_EQ(decoded.begin()->second, rank);
		Rewardable::Limiter limiter;
		limiter.secondary = decoded;
		attackerSideHero->setSecSkillLevel(diplomacy, rank - 1, ChangeValueMode::ABSOLUTE);
		EXPECT_FALSE(limiter.heroAllowed(attackerSideHero));
		attackerSideHero->setSecSkillLevel(diplomacy, rank, ChangeValueMode::ABSOLUTE);
		EXPECT_TRUE(limiter.heroAllowed(attackerSideHero));
	}
}

TEST_F(LegacyRewardSkillFilterTest, ModuleScopedLibraryDiplomacyKeepsCoreIdentityWithoutNewRules)
{
	startGame();
	ASSERT_FALSE(newHorizonsHeroes::usesRules(gameState()->getHeroDevelopmentRules()));
	ASSERT_TRUE(gameState()->getHeroPerkRules().isNull());
	ASSERT_TRUE(gameState()->getHeroCapabilityRules().isNull());
	GameRandomizer randomizer(*gameState());
	JsonRandom loader(gameState().get(), randomizer);
	for(int rank = 1; rank <= 3; ++rank)
	{
		const auto decoded = loader.loadSecondaries(authoredLibraryDiplomacy(rank), {});
		ASSERT_EQ(decoded.size(), 1u);
		EXPECT_EQ(decoded.begin()->first, SecondarySkill(SecondarySkill::DIPLOMACY));
		EXPECT_EQ(decoded.begin()->second, rank);
	}
}
