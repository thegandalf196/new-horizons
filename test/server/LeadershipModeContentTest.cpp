/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/hero/ClassSkillOdds.h"
#include "../../lib/entities/hero/LeadershipModeContent.h"
#include "../../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/entities/hero/SkillChoiceEligibility.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorProjectState.h"
#include "../../server/CGameHandler.h"
#include "../../server/TurnTimerHandler.h"
#include "../../server/battles/BattleProcessor.h"
#include "../../server/processors/HeroPoolProcessor.h"
#include "../../server/processors/PlayerMessageProcessor.h"
#include "../../server/processors/TurnOrderProcessor.h"
#include "../../server/queries/QueriesProcessor.h"

namespace leadershipModeContentTest
{

namespace
{
constexpr PlayerColor HUMAN(0);
SecondarySkill skillId(const char * identity) { return SecondarySkill(SecondarySkill::decode(identity)); }

class LeadershipModeContentTest : public TinyMapGameTest,
	public ::testing::WithParamInterface<LeadershipMode>
{
protected:
	Services * gameServices() override { return LIBRARY; }
	void configureWorldInitialization(StartInfo & info, GameRandomizer & rng) const override
	{
		info.extraOptionsInfo.leadershipMode = GetParam();
		rng.setSeed(1337);
	}
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
		auto perks = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
		perks.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
	}
	void prepare(const char * identity = "core:orrin")
	{
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36, false).playerActive(HUMAN)
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(identity)), HUMAN)
			.heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(map));
		hero = findHeroByOwner(HUMAN);
		ASSERT_NE(hero, nullptr);
		server = std::make_unique<GameHandlerTestServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		handler->randomizer->setSeed(1337);
		handler->onAdvInterfaceReady(HUMAN);
	}
	void TearDown() override
	{
		handler.reset();
		server.reset();
		TinyMapGameTest::TearDown();
	}
	bool noMode() const { return GetParam() == LeadershipMode::NO; }

	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;
	CGHeroInstance * hero = nullptr;
};

std::string modeName(const ::testing::TestParamInfo<LeadershipMode> & info)
{
	return leadershipModes::key(info.param);
}
}

TEST_P(LeadershipModeContentTest, AuthorityIsHiddenFromOffersTeachersAndRandomRewardsOnlyInNo)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto authority = skillId(leadershipModeContent::AUTHORITY_ID);
	ASSERT_NE(authority, SecondarySkill::NONE) << "Stable Authority ID stays registered in every mode";
	EXPECT_EQ(gameState()->isAllowed(authority), !noMode());
	EXPECT_EQ(hero->cb->isAllowed(authority), !noMode());
	if(noMode())
		EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, authority));
	if(newHorizonsHeroes::usesFourOfferProgression(hero->getPerkState().getRules()))
	{
		const auto candidates = newHorizonsHeroes::fourOfferCandidates(*gameState(), *hero);
		const bool listed = std::any_of(candidates.begin(), candidates.end(),
			[&](const auto & candidate) { return candidate.skill == authority; });
		if(noMode())
			EXPECT_FALSE(listed) << "Filtered before weights; the AI receives the same list";
		for(int seed = 0; seed < 24 && noMode(); ++seed)
		{
			handler->randomizer->setSeed(seed);
			const auto offer = handler->randomizer->rollFourOfferProgression(hero);
			for(const auto offered : offer.skills)
				EXPECT_NE(offered, authority);
		}
	}
	EXPECT_EQ(leadershipModeContent::grantedSkill(gameState().get(), authority),
		noMode() ? skillId(leadershipModeContent::NO_MODE_AUTHORITY_REPLACEMENT_ID) : authority);
}

TEST_P(LeadershipModeContentTest, AuthoredAuthorityGrantResolvesToItsReplacementAtTheSameRank)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto authority = skillId(leadershipModeContent::AUTHORITY_ID);
	const auto discipline = skillId(leadershipModeContent::NO_MODE_AUTHORITY_REPLACEMENT_ID);
	const int disciplineBefore = hero->getSecSkillLevel(discipline);
	handler->changeSecSkill(hero, authority, 2, ChangeValueMode::ABSOLUTE);
	if(noMode())
	{
		EXPECT_EQ(hero->getSecSkillLevel(authority), 0);
		EXPECT_EQ(hero->getSecSkillLevel(discipline), std::max(2, disciplineBefore));
	}
	else
		EXPECT_EQ(hero->getSecSkillLevel(authority), 2);

	std::vector<std::pair<SecondarySkill, ui8>> start = {{authority, 2}, {discipline, 1}};
	leadershipModeContent::resolveStartingSkills(GetParam(), start);
	if(noMode())
	{
		ASSERT_EQ(start.size(), 1u);
		EXPECT_EQ(start.front().first, discipline);
		EXPECT_EQ(start.front().second, 2);
	}
	else
		EXPECT_EQ(start.size(), 2u);
}

TEST_P(LeadershipModeContentTest, NecromancyTextFollowsTheMode)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:isra"));
	const auto & rules = hero->getPerkState().getRules();
	const auto & necromancy = rules["skills"]["new-horizons:necromancy"];
	ASSERT_TRUE(necromancy.isStruct());
	for(const auto * rank : {"basic", "advanced", "expert"})
	{
		SCOPED_TRACE(rank);
		const bool mentions = necromancy["ranks"][rank]["description"].String().find("Leadership") != std::string::npos
			|| necromancy["ranks"][rank]["details"].String().find("Leadership") != std::string::npos;
		EXPECT_EQ(mentions, !noMode());
		EXPECT_NE(necromancy["ranks"][rank]["description"].String().find("raise Skeletons"), std::string::npos);
	}
	std::string lordText;
	for(const auto & perk : necromancy["perks"].Vector())
		if(perk["id"].String() == "new-horizons:necromancy.lordOfTheDead")
			lordText = perk["description"].String();
	EXPECT_EQ(lordText.find("+25% maximum Health") != std::string::npos, noMode());

	EXPECT_EQ(leadershipModes::discountsSkeletonRequirement(GetParam()), !noMode());
}

TEST_P(LeadershipModeContentTest, DevelopDwellingUsesAFixedAttributeRateOnlyInNo)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:christian"));
	using namespace newHorizonsGovernors;
	const auto rate = workRate(*hero, ProjectType::DWELLING);
	if(noMode())
		EXPECT_EQ(rate.attributes, rate.base * leadershipModeContent::NO_MODE_DWELLING_ATTRIBUTE_RATING / 10000);
	EXPECT_EQ(rate.base, 100 * WORK_SCALE);
	EXPECT_LE(rate.total, rate.base * 2);
}

TEST_P(LeadershipModeContentTest, ClassSkillOddsListAuthorityAndCountItsWeightOnlyWhenItIsOffered)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto authority = skillId(leadershipModeContent::AUTHORITY_ID);
	const auto & savedRow = hero->getPrimaryGrowthRules()["skillOfferWeights"];
	const int authorityWeight = static_cast<int>(savedRow[leadershipModeContent::AUTHORITY_ID].Integer());
	ASSERT_GT(authorityWeight, 0) << "the saved class row keeps Authority in every mode";

	const auto odds = newHorizonsHeroes::classSkillOdds(*hero);
	ASSERT_FALSE(odds.empty());
	const bool listed = std::any_of(odds.begin(), odds.end(), [&](const auto & entry) { return entry.skill == authority; });
	EXPECT_EQ(listed, !noMode());

	int savedTotal = 0;
	for(const auto & entry : odds)
		savedTotal += static_cast<int>(savedRow[entry.key].Integer());
	EXPECT_EQ(newHorizonsHeroes::totalWeight(odds), savedTotal) << "shares divide by the listed rows only";
	for(const auto & entry : odds)
		EXPECT_FALSE(leadershipModeContent::hidesSkill(GetParam(), entry.skill)) << entry.key;
}

INSTANTIATE_TEST_SUITE_P(AllModes, LeadershipModeContentTest,
	::testing::Values(LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD), modeName);
}
