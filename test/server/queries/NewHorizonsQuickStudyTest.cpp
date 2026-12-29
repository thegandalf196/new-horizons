/*
 * NewHorizonsQuickStudyTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "../../PerkStateFixture.h"
#include "../../hero/HistoricalLevelOfferFixture.h"
#include "../../PerkTestSetup.h"
#include "../../HeroLevelUpTestReplies.h"

#include <gtest/gtest.h>

#include "../battles/FullGameSnapshotTypes.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/constants/Enumerations.h"
#include "../../../lib/constants/EntityIdentifiers.h"
#include "../../../lib/CSkillHandler.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/entities/hero/NewHorizonsPerkState.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/networkPacks/PacksForServer.h"
#include "../../../lib/mapObjects/NewHorizonsLevelUpOffer.h"
#include "../../../lib/entities/hero/NewHorizonsLearning.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/entities/hero/SkillChoiceEligibility.h"
#include "../../../lib/entities/hero/NewHorizonsGenieSage.h"
#include "../../../server/queries/HeroLevelUpOffer.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/queries/MapQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../mock/TinyH3MBuilder.h"
#include "../../mock/TinyMapGameTest.h"

namespace
{
constexpr auto LEARNING_SKILL = "new-horizons:learning";
constexpr auto MENTOR = "new-horizons:learning.mentor";
constexpr auto QUICK_STUDY = "new-horizons:learning.connoisseur";

class OfferRecordingServer : public GameHandlerTestServer
{
public:
	using GameHandlerTestServer::GameHandlerTestServer;
	std::vector<HeroLevelUp> offers;
	std::vector<bool> acknowledgements;
	std::vector<std::string> events;
	void sendPack(CPackForClient & pack, GameConnectionID connection) override
	{
		if(const auto * ack = dynamic_cast<const PackageApplied *>(&pack))
		{
			acknowledgements.push_back(ack->result);
			events.push_back(ack->result ? "accepted" : "rejected");
		}
		GameHandlerTestServer::sendPack(pack, connection);
	}
	void applyPack(CPackForClient & pack) override
	{
		if(const auto * offer = dynamic_cast<const HeroLevelUp *>(&pack))
			{ offers.push_back(*offer); events.push_back("offer"); }
		if(dynamic_cast<const QueryResolved *>(&pack))
			events.push_back("resolved");
		GameHandlerTestServer::applyPack(pack);
	}
};

struct ExpectedOffer
{
	std::vector<SecondarySkill> skills;
	std::vector<newHorizonsHeroes::PerkOfferCandidate> perks;
	int64_t perkOfferSeed = 0;
};

ExpectedOffer prepareExpectedOffer(GameRandomizer & randomizer, const CGHeroInstance * hero)
{
	ExpectedOffer result;
	const auto level = static_cast<int32_t>(hero->level) + 1;
	randomizer.withHeroOfferSeed(hero, randomizer.heroLevelSeed(heroLevelDraws::Kind::SKILL_OFFER, hero, level),
		[&]() { result.skills = randomizer.rollSecondarySkills(hero); });
	const auto & perkState = hero->getPerkState();
	if(!newHorizonsHeroes::usesPerkRules(perkState.getRules()))
		return result;

	std::erase_if(result.skills, [hero, &perkState](SecondarySkill skill)
	{
		const auto * definition = LIBRARY->skillh->getById(skill);
		return !definition || !perkState.canAdvanceSkillNormally(definition->getJsonKey(),
			hero->getSecSkillLevel(skill));
	});
	const size_t maxSkillChoices = static_cast<size_t>(perkState.getRules()["maxSkillChoices"].Integer());
	if(result.skills.size() > maxSkillChoices)
		result.skills.resize(maxSkillChoices);

	// Perks wait for the chosen rank, so a level draws no perk seed.
	return result;
}

class NewHorizonsQuickStudyTest : public TinyMapGameTest
{
protected:
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			historicalLevelOffer::heroes());
		auto perkRules = historicalLevelOffer::perks();
		// Historical controls capture absence even after installed defaults opt in.
		perkRules.Struct().erase("connoisseurPolicy");
		for(auto & perk : perkRules["skills"][LEARNING_SKILL]["perks"].Vector())
		{
			if(perk["id"].String() == QUICK_STUDY || perk["id"].String() == MENTOR)
				perk["effect"]["status"].String() = "active";
		}
		perkRules.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perkRules);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_MASTERIES, JsonNode());
	}

	void startGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false)
			.playerActive(PlayerColor(0))
			.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
			.heroGarrison({{CreatureID(0), 10}});
		startWithMap(std::move(builder));

		hero = findHeroByOwner(PlayerColor(0));
		ASSERT_NE(hero, nullptr);
		server = std::make_unique<OfferRecordingServer>(gameState(), PlayerColor(0));
		gameHandler = std::make_unique<CGameHandler>(*server, gameState());
		gameHandler->randomizer->setSeed(1337);
	}

	void setLearningRank(int rank)
	{
		const int skillId = SecondarySkill::decode(LEARNING_SKILL);
		ASSERT_GE(skillId, 0);
		hero->setSecSkillLevel(SecondarySkill(skillId), rank, ChangeValueMode::ABSOLUTE);
	}

	void selectQuickStudy()
	{
		setLearningRank(MasteryLevel::BASIC);
		hero->applyPerkSelection({LEARNING_SKILL, MENTOR});
		setLearningRank(MasteryLevel::ADVANCED);
		hero->applyPerkSelection({LEARNING_SKILL, QUICK_STUDY});
	}

	void markQuickStudyPlanned(bool historicalSnapshot = false)
	{
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
		// This historical saved selection predates strict active-prefix validation.
		if(historicalSnapshot)
			perkStateFixture::editRules(state, [&](JsonNode & rules) { rules.Struct().erase("perkProgressionPolicyVersion"); });
		perkStateFixture::editRules(state, [&](JsonNode & rules)
		{
			for(auto & perk : rules["skills"][LEARNING_SKILL]["perks"].Vector())
				if(perk["id"].String() == QUICK_STUDY)
					perk["effect"]["status"].String() = "planned";
		});
	}

	void restrictPoolTo(const std::vector<SecondarySkill> & cards)
	{
		auto growthRules = hero->getPrimaryGrowthRules();
		const SecondarySkill authority(SecondarySkill::decode("new-horizons:authority"));
		for(auto & [name, weight] : growthRules["skillOfferWeights"].Struct())
			if(name != "new-horizons:authority" && std::none_of(cards.begin(), cards.end(), [&name](SecondarySkill skill)
				{ return name == SecondarySkill::encode(skill.getNum()); }))
				weight.Integer() = 0;
		hero->replaceCapturedPrimaryGrowthRules(growthRules);
		ASSERT_GT(newHorizonsHeroes::skillOfferWeight(hero->getPrimaryGrowthRules(), authority).value_or(0), 0);
		if(!vstd::contains(cards, authority))
		{
			gameState()->getMap().allowedAbilities.erase(authority);
			ASSERT_FALSE(hero->canLearnSkill(authority));
		}
	}

	void expectLevelUp(int reachedLevel, bool expectReroll)
	{
		const auto owner = hero->getOwner();
		gameHandler->onAdvInterfaceReady(owner); // Would apply a level that is already earned.
		hero->level = reachedLevel - 1;
		hero->setExperience(LIBRARY->heroh->reqExp(reachedLevel), ChangeValueMode::ABSOLUTE);

		CMemorySerializer randomizerSnapshot;
		randomizerSnapshot.oser & *gameHandler->randomizer;
		GameRandomizer expectedRandomizer(*gameState());
		randomizerSnapshot.iser & expectedRandomizer;
		const auto expectedPrimaryGains = expectedRandomizer.rollPrimarySkillsForLevelup(hero);
		auto expectedOffer = prepareExpectedOffer(expectedRandomizer, hero);
		(void)expectReroll; // Connoisseur never redraws automatically.

		gameHandler->expGiven(hero);
		const auto query = openLevelUp();
		ASSERT_NE(query, nullptr);
		EXPECT_EQ(query->hlu.primaryGains, expectedPrimaryGains);
		EXPECT_EQ(query->hlu.skills, expectedOffer.skills);
		EXPECT_EQ(query->hlu.perks, expectedOffer.perks);
		EXPECT_EQ(query->hlu.perkOfferSeed, expectedOffer.perkOfferSeed);
		EXPECT_EQ(hero->level, reachedLevel);

		// Asking again must not spend another draw.
		gameHandler->resumeHeroProgression(owner);
		EXPECT_EQ(openLevelUp()->hlu.skills, query->hlu.skills);
		EXPECT_EQ(gameHandler->randomizer->rollSecondarySkills(hero),
			expectedRandomizer.rollSecondarySkills(hero));
		EXPECT_EQ(gameHandler->randomizer->getDefault().nextInt(),
			expectedRandomizer.getDefault().nextInt());

		ASSERT_FALSE(query->hlu.skills.empty());
		// Another Skill than Learning, whose next rank could make a redraw available.
		const auto & offered = query->hlu.skills;
		const auto chosen = std::ranges::find_if(offered, [](SecondarySkill skill)
			{ return SecondarySkill::encode(skill.getNum()) != LEARNING_SKILL; });
		ASSERT_NE(chosen, offered.end());
		const auto skill = *chosen;
		ASSERT_TRUE(answerChoice(*gameHandler, query, static_cast<int32_t>(chosen - offered.begin())));
		ASSERT_TRUE(finishGrantedTier(skill));
	}

	/// The open Skill or perk choice of the hero as it is now.
	std::shared_ptr<OpenHeroChoice> openLevelUp() const { return ::openLevelUp(*gameHandler, hero->getOwner()); }
	std::set<SecondarySkill> rerollCandidates() const
	{
		return newHorizonsLevelUp::rerollCandidates(*gameHandler, *hero, newHorizonsLevelUp::currentOffer(*hero), 0);
	}
	HeroChoice & stored() { return hero->accessChoices().current.value(); }
	bool answer(QueryID id, int32_t option)
	{
		HeroChoiceReply reply;
		reply.player = hero->getOwner();
		reply.hero = hero->id;
		reply.id = id;
		reply.option = option;
		return gameHandler->heroChoiceReply(reply);
	}

	void enableOptionalPolicy(int = 1)
	{
		auto rules = hero->getPerkState().getRules();
		rules["connoisseurPolicy"]["version"].Integer() = 1;
		const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState()).replaceRules(std::move(rules));
	}

	std::shared_ptr<OpenHeroChoice> openOptionalOffer(int level)
	{
		hero->level = level - 1;
		hero->setExperience(LIBRARY->heroh->reqExp(level), ChangeValueMode::ABSOLUTE);
		gameHandler->onAdvInterfaceReady(hero->getOwner());
		gameHandler->expGiven(hero);
		return openLevelUp();
	}

	bool acquireProdigyFromCurrentOffer()
	{
		const auto query = openLevelUp();
		if(!query)
			return false;
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(hero->getPerkState(), 10000); ++seed)
		{
			const auto offer = perkTestSetup::forPerk(hero->getPerkState(), "new-horizons:learning.prodigy", [this](const std::string & skill)
				{ return hero->getPerkSkillRank(skill); }, seed, hero->getPerkOfferWeightContext());
			for(size_t i = 0; i < offer.size(); ++i)
				if(offer[i].selection.perkId == "new-horizons:learning.prodigy")
				{
					stored().perks = offer;
					stored().perkOfferSeed = seed;
					return answerChoice(*gameHandler, query, static_cast<int32_t>(query->hlu.skills.size() + i));
				}
		}
		return false;
	}

	bool finishGrantedTier(SecondarySkill skill)
	{
		const auto query = openLevelUp();
		if(!query || !query->hlu.skills.empty() || query->hlu.perks.empty()
			|| query->hlu.reachedLevel != hero->getChoices().openedLevel(hero->level) || query->hlu.optionalRerollAvailable)
			return false;
		const auto expected = hero->getPerkState().candidatesForSkillTier(
			SecondarySkill::encode(skill.getNum()), hero->getSecSkillLevel(skill));
		if(query->hlu.perks != expected)
			return false;
		// Prodigy grants a further level, which would disturb the authored level count.
		const auto ordinary = std::find_if(expected.begin(), expected.end(), [](const auto & candidate)
			{ return candidate.selection.perkId != "new-horizons:learning.prodigy"; });
		if(ordinary == expected.end())
			return false;
		const auto selected = ordinary->selection;
		return answerChoice(*gameHandler, query, static_cast<int32_t>(ordinary - expected.begin()))
			&& hero->getPerkState().hasSelection(selected.skillId, selected.perkId);
	}

	int finishNormalChoices()
	{
		int count = 0;
		while(const auto query = openLevelUp())
		{
			const auto reply = ordinaryLevelUpReply(*query, *gameState());
			if(++count > 12 || !reply || static_cast<size_t>(*reply) >= query->hlu.skills.size())
				return -1;
			const auto skill = query->hlu.skills.at(*reply);
			// Each earned level has a distinct, non-growing tier follow-up.
			if(!answerChoice(*gameHandler, query, *reply) || !finishGrantedTier(skill))
				return -1;
		}
		return count;
	}

	std::unique_ptr<GameRandomizer> cloneRandomizer()
	{
		CMemorySerializer snapshot;
		snapshot.oser & *gameHandler->randomizer;
		auto result = std::make_unique<GameRandomizer>(*gameState());
		snapshot.iser & *result;
		return result;
	}

	std::vector<std::byte> randomizerBytes()
	{
		CMemorySerializer snapshot;
		snapshot.oser & *gameHandler->randomizer;
		return snapshot.extractBuffer();
	}

	CGHeroInstance * hero = nullptr;
	std::unique_ptr<OfferRecordingServer> server;
	std::unique_ptr<CGameHandler> gameHandler;
};
}

TEST_F(NewHorizonsQuickStudyTest, NeverRedrawsInitialOfferAutomatically)
{
	startGame();
	setLearningRank(MasteryLevel::ADVANCED);
	selectQuickStudy();
	ASSERT_TRUE(hero->hasActivePerk(LEARNING_SKILL, QUICK_STUDY));

	expectLevelUp(5, true);
	expectLevelUp(10, true);
	expectLevelUp(13, false);
}

TEST_F(NewHorizonsQuickStudyTest, DoesNotRerollWithoutThePerkSelected)
{
	startGame();
	setLearningRank(MasteryLevel::ADVANCED);
	EXPECT_FALSE(hero->hasActivePerk(LEARNING_SKILL, QUICK_STUDY));
	expectLevelUp(5, false);
}

TEST_F(NewHorizonsQuickStudyTest, DoesNotRerollBelowThePerkRequiredRank)
{
	startGame();
	selectQuickStudy();
	setLearningRank(MasteryLevel::BASIC);
	EXPECT_FALSE(hero->hasActivePerk(LEARNING_SKILL, QUICK_STUDY));
	expectLevelUp(5, false);
}

TEST_F(NewHorizonsQuickStudyTest, DoesNotRerollWhenTheSavedPerkDefinitionIsPlanned)
{
	startGame();
	selectQuickStudy();
	markQuickStudyPlanned(true);
	EXPECT_FALSE(hero->hasActivePerk(LEARNING_SKILL, QUICK_STUDY));
	expectLevelUp(5, false);
}

TEST_F(NewHorizonsQuickStudyTest, DoesNotRerollAtANonFifthLevelWithThePerkActive)
{
	startGame();
	setLearningRank(MasteryLevel::ADVANCED);
	selectQuickStudy();
	ASSERT_TRUE(hero->hasActivePerk(LEARNING_SKILL, QUICK_STUDY));

	expectLevelUp(4, false);
}

TEST_F(NewHorizonsQuickStudyTest, OptionalPolicyShowsInitialOfferAndDeclineConsumesNoRerollDraw)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	hero->level = 2;
	auto expected = cloneRandomizer();
	expected->rollPrimarySkillsForLevelup(hero);
	const auto initial = prepareExpectedOffer(*expected, hero);
	const auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	EXPECT_TRUE(query->hlu.optionalRerollAvailable);
	EXPECT_EQ(query->hlu.skills, initial.skills);
	EXPECT_EQ(query->hlu.perks, initial.perks);
	EXPECT_EQ(query->hlu.perkOfferSeed, initial.perkOfferSeed);
	const auto beforeExposure = randomizerBytes();
	gameHandler->resumeHeroProgression(hero->getOwner());
	EXPECT_EQ(randomizerBytes(), beforeExposure);
	CMemorySerializer expectedSnapshot;
	expectedSnapshot.oser & *expected;
	EXPECT_EQ(randomizerBytes(), expectedSnapshot.extractBuffer());
	ASSERT_TRUE(answerChoice(*gameHandler, query, 0));
	EXPECT_EQ(hero->level, 3);
}

TEST_F(NewHorizonsQuickStudyTest, OptionalRerollReplacesOnlySelectedSkillOnceWithoutAnotherLevel)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	auto query = openOptionalOffer(6);
	ASSERT_NE(query, nullptr);
	ASSERT_TRUE(query->hlu.optionalRerollAvailable);
	const auto oldID = query->queryID;
	const auto oldPrimary = query->hlu.primaryGains;
	const auto selections = hero->getPerkState().getSelected();
	const auto beforeReroll = randomizerBytes();
	const auto held = query->hlu;
	const auto candidates = rerollCandidates();
	ASSERT_FALSE(candidates.empty());
	ASSERT_TRUE(answer(oldID, newHorizonsLevelUp::REROLL_REPLY));
	query = openLevelUp();
	ASSERT_NE(query, nullptr);
	EXPECT_NE(query->queryID, oldID);
	EXPECT_EQ(query->hlu.replacesQueryID, QueryID::NONE);
	ASSERT_GE(server->offers.size(), 2u);
	EXPECT_EQ(server->offers.back().replacesQueryID, oldID);
	EXPECT_FALSE(query->hlu.optionalRerollAvailable);
	ASSERT_EQ(query->hlu.skills.size(), held.skills.size());
	EXPECT_NE(query->hlu.skills.front(), held.skills.front());
	EXPECT_TRUE(candidates.contains(query->hlu.skills.front()));
	for(size_t i = 1; i < held.skills.size(); ++i)
		EXPECT_EQ(query->hlu.skills[i], held.skills[i]);
	EXPECT_EQ(query->hlu.perks, held.perks);
	EXPECT_EQ(query->hlu.perkOfferSeed, held.perkOfferSeed);
	EXPECT_EQ(query->hlu.primaryGains, oldPrimary);
	EXPECT_EQ(hero->level, 6);
	EXPECT_EQ(hero->getPerkState().getSelected(), selections);
	EXPECT_EQ(randomizerBytes(), beforeReroll) << "the reroll follows from the offer's own seed";
	EXPECT_FALSE(query->hlu.optionalRerollAvailable);
	EXPECT_FALSE(answer(oldID, 0));
	EXPECT_FALSE(answer(oldID, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	gameHandler->resumeHeroProgression(hero->getOwner());
	EXPECT_EQ(randomizerBytes(), beforeReroll);
	EXPECT_EQ(openLevelUp()->hlu.skills, query->hlu.skills);
	ASSERT_TRUE(answerChoice(*gameHandler, query, 0));
	EXPECT_EQ(hero->level, 6);
}

TEST_F(NewHorizonsQuickStudyTest, OptionalCadenceAndEligibilityAreAuthoritative)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	for(int level : {3, 4, 5, 6, 9})
	{
		const auto query = openOptionalOffer(level);
		ASSERT_NE(query, nullptr);
		EXPECT_TRUE(query->hlu.optionalRerollAvailable);
		ASSERT_FALSE(query->hlu.skills.empty());
		ASSERT_TRUE(answerChoice(*gameHandler, query, 0));
		ASSERT_TRUE(finishGrantedTier(query->hlu.skills.front()));
		ASSERT_EQ(hero->level, level);
	}
}

TEST_F(NewHorizonsQuickStudyTest, RerollRejectsLostRankPlannedPerkAndWrongPlayerWithoutDraws)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	const auto before = randomizerBytes();
	auto foreign = choiceReply(*query, newHorizonsLevelUp::REROLL_REPLY);
	foreign.player = PlayerColor(1);
	EXPECT_FALSE(gameHandler->heroChoiceReply(foreign));
	setLearningRank(MasteryLevel::BASIC);
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	setLearningRank(MasteryLevel::ADVANCED);
	auto planned = hero->getPerkState().getRules();
	for(auto & perk : planned["skills"][LEARNING_SKILL]["perks"].Vector())
		if(perk["id"].String() == QUICK_STUDY)
			perk["effect"]["status"].String() = "planned";
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	const auto active = state.getRules();
	EXPECT_THROW(state.replaceRules(planned), std::runtime_error);
	EXPECT_EQ(state.getRules(), active);
	// Only an older capture can retain a planned perk as a saved selection.
	markQuickStudyPlanned(true);
	ASSERT_FALSE(hero->hasActivePerk(LEARNING_SKILL, QUICK_STUDY));
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(randomizerBytes(), before);
}

TEST_F(NewHorizonsQuickStudyTest, RerollIsIndependentOfOpenQueriesAndRejectsStaleOffer)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	const auto before = randomizerBytes();
	auto blocking = std::make_shared<CGenericQuery>(gameHandler.get(), hero->getOwner(), [](auto) {});
	gameHandler->queries->addQuery(blocking);
	ASSERT_TRUE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(gameHandler->queries->topQuery(hero->getOwner()), blocking);
	gameHandler->queries->popQuery(blocking);
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_FALSE(answerChoice(*gameHandler, query, 0));
	EXPECT_EQ(randomizerBytes(), before);
}

TEST_F(NewHorizonsQuickStudyTest, PendingRerolledOfferIsSavedAndNeitherUndoneNorRepeated)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	ASSERT_TRUE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	const auto rerolled = openLevelUp();
	ASSERT_TRUE(rerolled);
	ASSERT_NE(rerolled->hlu.skills, query->hlu.skills);
	ASSERT_TRUE(gameHandler->heroChoiceReply(choiceReply(*rerolled, std::nullopt)));
	CMemorySerializer save;
	save.oser & *gameState();
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	save.iser.loadingGamestate = true;
	save.iser.cb = restored.get();
	save.iser & *restored;
	const auto * loaded = restored->getHero(hero->id);
	ASSERT_NE(loaded, nullptr);
	EXPECT_EQ(loaded->getChoices(), hero->getChoices());
	GameHandlerTestServer loadedServer(restored, loaded->getOwner());
	CGameHandler loadedHandler(loadedServer, restored);
	loadedHandler.QID = gameHandler->QID;
	loadedHandler.onAdvInterfaceReady(loaded->getOwner());
	const auto reopened = openChoice(loaded);
	ASSERT_TRUE(reopened);
	EXPECT_EQ(reopened->hlu.skills, rerolled->hlu.skills);
	EXPECT_FALSE(answerChoice(loadedHandler, reopened, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(openChoice(loaded)->hlu.skills, rerolled->hlu.skills);
	EXPECT_TRUE(answerChoice(loadedHandler, reopened, 0));
}

TEST_F(NewHorizonsQuickStudyTest, CompletedChoiceRoundTripsCapturedPolicyAtCurrentFormat)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	ASSERT_TRUE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	query = openLevelUp();
	ASSERT_NE(query, nullptr);
	ASSERT_FALSE(query->hlu.skills.empty());
	ASSERT_TRUE(answerChoice(*gameHandler, query, 0));
	ASSERT_TRUE(finishGrantedTier(query->hlu.skills.front()));
	EXPECT_TRUE(hero->getChoices().empty());
	CMemorySerializer save;
	ASSERT_EQ(save.oser.version, ESerializationVersion::CURRENT);
	ASSERT_NO_THROW(save.oser & *gameState());
	CGameState restored;
	restored.preInit(LIBRARY);
	save.iser.version = ESerializationVersion::CURRENT;
	save.iser.loadingGamestate = true;
	save.iser.cb = &restored;
	ASSERT_NO_THROW(save.iser & restored);
	const auto * loaded = restored.getHero(hero->id);
	ASSERT_NE(loaded, nullptr);
	EXPECT_EQ(loaded->level, 3);
	EXPECT_EQ(loaded->exp, hero->exp);
	EXPECT_EQ(loaded->getPerkState().getSelected(), hero->getPerkState().getSelected());
	EXPECT_EQ(loaded->getPerkState().getRules(), hero->getPerkState().getRules());
	EXPECT_EQ(newHorizonsHeroes::quickStudyRerollInterval(loaded->getPerkState().getRules()), 1);
}

TEST_F(NewHorizonsQuickStudyTest, CapturedPolicyIsConfigurableAndRejectsMalformedPresence)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy(4);
	const auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	EXPECT_TRUE(query->hlu.optionalRerollAvailable);
	auto rules = hero->getPerkState().getRules();
	EXPECT_THROW(newHorizonsHeroes::validateWeightedPerkSerialization(rules, true, true, true, false, true), std::runtime_error);
	EXPECT_NO_THROW(newHorizonsHeroes::validateWeightedPerkSerialization(rules, true, true, true, true, true));
	rules["connoisseurPolicy"]["interval"].Integer() = 3;
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(rules), std::runtime_error);
	rules["connoisseurPolicy"] = JsonNode();
	EXPECT_THROW(newHorizonsHeroes::validatePerkRules(rules), std::runtime_error);
}

TEST_F(NewHorizonsQuickStudyTest, IssuedSkillOnlyRerollLeavesPerksEmptyAndDrawsNothing)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	const auto held = query->hlu;
	ASSERT_FALSE(held.skills.empty());
	ASSERT_TRUE(held.perks.empty());
	ASSERT_EQ(held.perkOfferSeed, 0);
	const auto pool = hero->getPerkState().prepareOffer([this](const std::string & skill)
		{ return hero->getPerkSkillRank(skill); }, 0, hero->getPerkOfferWeightContext());
	ASSERT_FALSE(pool.empty()); // The independent sampler would have offered perks.
	const auto alternatives = rerollCandidates();
	ASSERT_FALSE(alternatives.empty());
	const auto before = randomizerBytes();
	const auto count = server->offers.size();
	ASSERT_TRUE(answer(held.queryID, newHorizonsLevelUp::REROLL_REPLY));
	query = openLevelUp();
	ASSERT_NE(query, nullptr);
	EXPECT_NE(query->queryID, held.queryID);
	EXPECT_EQ(server->offers.size(), count + 1);
	EXPECT_TRUE(query->hlu.perks.empty());
	EXPECT_EQ(query->hlu.perkOfferSeed, 0);
	EXPECT_EQ(randomizerBytes(), before);
	EXPECT_FALSE(answer(held.queryID, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(randomizerBytes(), before);
	EXPECT_EQ(hero->level, 3);
}

TEST_F(NewHorizonsQuickStudyTest, HistoricalMixedRerollKeepsTheCompleteSeededOffer)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto current = openOptionalOffer(3);
	ASSERT_NE(current, nullptr);
	auto offer = current->hlu;
	offer.perks = hero->getPerkState().prepareOffer([this](const std::string & skill)
		{ return hero->getPerkSkillRank(skill); }, 0, hero->getPerkOfferWeightContext());
	ASSERT_FALSE(offer.skills.empty());
	ASSERT_FALSE(offer.perks.empty());
	ASSERT_EQ(offer.perkOfferSeed, 0);
	// Model an already exposed mixed offer. Even a zero seed must keep its perk pool.
	auto mixed = presentOffer(*gameHandler, hero, offer);
	const auto id = mixed->queryID;
	const auto before = randomizerBytes();
	const auto count = server->offers.size();
	ASSERT_TRUE(answer(id, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(server->offers.size(), count + 1);
	mixed = openLevelUp();
	ASSERT_NE(mixed, nullptr);
	EXPECT_EQ(mixed->hlu.perks, offer.perks);
	EXPECT_EQ(mixed->hlu.perkOfferSeed, 0);
	EXPECT_NE(mixed->queryID, id);
	EXPECT_EQ(hero->level, 3);
	EXPECT_FALSE(answer(id, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(randomizerBytes(), before);
	EXPECT_EQ(hero->level, 3);
}

TEST_F(NewHorizonsQuickStudyTest, ReplacementEnvelopeRoundTripsAndRejectsOldWireBeforePrefix)
{
	HeroLevelUp offer;
	offer.reachedLevel = 6;
	offer.queryID = QueryID(9);
	offer.replacesQueryID = QueryID(8);
	CMemorySerializer current;
	current.oser.version = ESerializationVersion::NEW_HORIZONS_OPTIONAL_QUICK_STUDY;
	current.iser.version = ESerializationVersion::NEW_HORIZONS_OPTIONAL_QUICK_STUDY;
	offer.serialize(current.oser);
	HeroLevelUp restored;
	restored.serialize(current.iser);
	EXPECT_EQ(restored.reachedLevel, 6);
	EXPECT_EQ(restored.queryID, QueryID(9));
	EXPECT_EQ(restored.replacesQueryID, QueryID(8));
	EXPECT_FALSE(restored.optionalRerollAvailable);
	CMemorySerializer defaultWire;
	ASSERT_EQ(defaultWire.oser.version, ESerializationVersion::CURRENT);
	ASSERT_GE(defaultWire.oser.version, ESerializationVersion::NEW_HORIZONS_OPTIONAL_QUICK_STUDY);
	ASSERT_NO_THROW(offer.serialize(defaultWire.oser));
	HeroLevelUp defaultRestored;
	ASSERT_NO_THROW(defaultRestored.serialize(defaultWire.iser));
	EXPECT_EQ(defaultRestored.reachedLevel, offer.reachedLevel);
	EXPECT_EQ(defaultRestored.queryID, offer.queryID);
	EXPECT_EQ(defaultRestored.replacesQueryID, offer.replacesQueryID);
	EXPECT_EQ(defaultRestored.optionalRerollAvailable, offer.optionalRerollAvailable);
}

TEST_F(NewHorizonsQuickStudyTest, ReplyCommandAcknowledgesRerollAfterOfferWithoutResolving)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	const auto oldID = query->queryID;
	server->events.clear();
	auto request = choiceReply(*query, newHorizonsLevelUp::REROLL_REPLY);
	request.requestID = 17;
	gameHandler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);
	ASSERT_EQ(server->acknowledgements.size(), 1u);
	EXPECT_TRUE(server->acknowledgements.back());
	EXPECT_EQ(server->events, (std::vector<std::string>{"offer", "accepted"}));
	ASSERT_TRUE(openLevelUp());
	EXPECT_NE(openLevelUp()->queryID, oldID);
	EXPECT_EQ(hero->level, 3);
	server->events.clear();
	request.requestID = 18;
	gameHandler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);
	EXPECT_FALSE(server->acknowledgements.back());
	EXPECT_EQ(server->events, (std::vector<std::string>{"rejected"}));
}

TEST_F(NewHorizonsQuickStudyTest, LegacyCapturedAbsenceRoundTripsWithoutOptionalMigration)
{
	startGame();
	selectQuickStudy();
	CMemorySerializer save;
	auto original = hero->getPerkState();
	ASSERT_NO_THROW(save.oser & original);
	newHorizonsHeroes::PerkState restored;
	ASSERT_NO_THROW(save.iser & restored);
	EXPECT_FALSE(newHorizonsHeroes::quickStudyRerollInterval(restored.getRules()));
	const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState()) = restored;
	expectLevelUp(5, true);
}

TEST_F(NewHorizonsQuickStudyTest, DirectHeroSerializationUsesCurrentPolicyAndRetainsIdentityBooksAndPerks)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto random = randomizerBytes();
	CMemorySerializer current;
	ASSERT_EQ(current.oser.version, ESerializationVersion::CURRENT);
	ASSERT_NO_THROW(current.oser & *hero);
	const auto payload = current.extractBuffer();
	ASSERT_FALSE(payload.empty());
	CMemorySerializer reader(payload);
	reader.iser.version = ESerializationVersion::CURRENT;
	reader.iser.cb = gameState().get();
	CGHeroInstance restored(gameState().get());
	ASSERT_NO_THROW(reader.iser & restored);
	EXPECT_EQ(restored.id, hero->id);
	EXPECT_EQ(restored.getHeroTypeID(), hero->getHeroTypeID());
	EXPECT_EQ(restored.getSpellsInSpellbook(), hero->getSpellsInSpellbook());
	EXPECT_EQ(restored.level, hero->level);
	EXPECT_EQ(restored.exp, hero->exp);
	EXPECT_EQ(restored.getPerkState().getSelected(), hero->getPerkState().getSelected());
	EXPECT_EQ(restored.getPerkState().getRules(), hero->getPerkState().getRules());
	// Invalid replacement cannot poison the admitted hero or its saved state.
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	const auto captured = state.getRules();
	auto rules = captured;
	rules["connoisseurPolicy"]["interval"].Integer() = 3;
	EXPECT_THROW(state.replaceRules(rules), std::runtime_error);
	EXPECT_EQ(state.getRules(), captured);
	CMemorySerializer valid;
	EXPECT_NO_THROW(valid.oser & *hero);
	EXPECT_FALSE(valid.extractBuffer().empty());
	EXPECT_EQ(randomizerBytes(), random);
}

TEST_F(NewHorizonsQuickStudyTest, RejectedRerollConfirmsHeldOfferBeforeAckWithoutGrowthOrDraws)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	stored().rerollAvailable = false;
	const auto held = openLevelUp()->hlu;
	const auto idCounter = gameHandler->QID;
	const auto before = randomizerBytes();
	CMemorySerializer globalBefore;
	CRandomGenerator::getDefault().serialize(globalBefore.oser);
	server->events.clear();
	auto request = choiceReply(*query, newHorizonsLevelUp::REROLL_REPLY);
	request.requestID = 21;
	gameHandler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);
	EXPECT_EQ(server->events, (std::vector<std::string>{"offer", "rejected"}));
	const auto confirmed = server->offers.back();
	EXPECT_EQ(confirmed.queryID, held.queryID);
	EXPECT_EQ(confirmed.replacesQueryID, held.queryID);
	EXPECT_FALSE(confirmed.optionalRerollAvailable);
	EXPECT_EQ(confirmed.skills, held.skills);
	EXPECT_EQ(confirmed.perks, held.perks);
	EXPECT_EQ(confirmed.perkOfferSeed, held.perkOfferSeed);
	EXPECT_EQ(confirmed.primaryGains, held.primaryGains);
	EXPECT_EQ(openLevelUp()->hlu.optionalRerollAvailable, held.optionalRerollAvailable);
	EXPECT_EQ(gameHandler->QID, idCounter);
	EXPECT_EQ(hero->level, 4);
	EXPECT_EQ(randomizerBytes(), before);
	EXPECT_NO_THROW(newHorizonsHeroes::applyLevelUpOffer(hero, confirmed));
	EXPECT_NO_THROW(newHorizonsHeroes::applyLevelUpOffer(hero, confirmed));
	EXPECT_EQ(hero->level, 4);
	EXPECT_EQ(randomizerBytes(), before);
	CMemorySerializer globalAfter;
	CRandomGenerator::getDefault().serialize(globalAfter.oser);
	EXPECT_EQ(globalAfter.extractBuffer(), globalBefore.extractBuffer());
	server->events.clear();
	ASSERT_FALSE(query->hlu.skills.empty());
	ASSERT_TRUE(answerChoice(*gameHandler, query, 0));
	EXPECT_EQ(server->events, (std::vector<std::string>{"resolved", "offer"}));
	server->events.clear();
	ASSERT_TRUE(finishGrantedTier(query->hlu.skills.front()));
	EXPECT_EQ(server->events, (std::vector<std::string>{"resolved"}));
	EXPECT_EQ(hero->level, 4);
	EXPECT_EQ(randomizerBytes(), before);
}

TEST_F(NewHorizonsQuickStudyTest, RerollConfirmationRequiresCurrentOwnerAndNumber)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	stored().rerollAvailable = false;
	const auto before = randomizerBytes();
	const auto count = server->offers.size();
	auto foreign = choiceReply(*query, newHorizonsLevelUp::REROLL_REPLY);
	foreign.player = PlayerColor(1);
	EXPECT_FALSE(gameHandler->heroChoiceReply(foreign));
	EXPECT_FALSE(answer(QueryID(query->queryID.getNum() + 1), newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(server->offers.size(), count);
	const auto idCounter = gameHandler->QID;
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::REROLL_REPLY));
	EXPECT_EQ(server->offers.back().queryID, query->queryID);
	EXPECT_EQ(server->offers.back().replacesQueryID, query->queryID);
	EXPECT_FALSE(server->offers.back().optionalRerollAvailable);
	EXPECT_EQ(gameHandler->QID, idCounter);
	EXPECT_EQ(server->offers.size(), count + 1);
	EXPECT_EQ(randomizerBytes(), before);
}

TEST_F(NewHorizonsQuickStudyTest, SameIdConfirmationRejectsWrongHeroOwnerAndLevelWithoutApplyingGains)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(3);
	ASSERT_NE(query, nullptr);
	const auto before = randomizerBytes();
	auto confirmation = query->hlu;
	confirmation.replacesQueryID = confirmation.queryID;
	ASSERT_TRUE(confirmation.optionalRerollAvailable);
	CMemorySerializer wire;
	wire.oser & confirmation;
	HeroLevelUp decoded;
	wire.iser & decoded;
	EXPECT_TRUE(decoded.optionalRerollAvailable);
	EXPECT_EQ(decoded.queryID, decoded.replacesQueryID);
	EXPECT_NO_THROW(newHorizonsHeroes::applyLevelUpOffer(hero, decoded));
	EXPECT_TRUE(stored().rerollAvailable);
	confirmation.player = PlayerColor(1);
	EXPECT_THROW(newHorizonsHeroes::applyLevelUpOffer(hero, confirmation), std::runtime_error);
	confirmation.player = hero->getOwner();
	confirmation.heroId = ObjectInstanceID::NONE;
	EXPECT_THROW(newHorizonsHeroes::applyLevelUpOffer(hero, confirmation), std::runtime_error);
	confirmation.heroId = hero->id;
	++confirmation.reachedLevel;
	EXPECT_THROW(newHorizonsHeroes::applyLevelUpOffer(hero, confirmation), std::runtime_error);
	EXPECT_EQ(hero->level, 3);
	EXPECT_EQ(randomizerBytes(), before);
	const auto originalID = query->queryID;
	ASSERT_TRUE(answer(originalID, newHorizonsLevelUp::REROLL_REPLY));
	ASSERT_TRUE(openLevelUp());
	EXPECT_NE(openLevelUp()->queryID, originalID);
	EXPECT_FALSE(openLevelUp()->hlu.optionalRerollAvailable);
	EXPECT_EQ(hero->level, 3);
}

TEST_F(NewHorizonsQuickStudyTest, RejectedRegistryReplacementPreservesHeldRerollAndRng)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	auto rules = state.getRules();
	rules["schemaVersion"].Integer() = 99;
	const auto before = randomizerBytes();
	const auto offers = server->offers.size();
	EXPECT_THROW(state.replaceRules(rules), std::runtime_error);
	EXPECT_EQ(server->offers.size(), offers);
	EXPECT_TRUE(hero->getChoices().isCurrent(query->queryID));
	EXPECT_EQ(hero->level, 4);
	EXPECT_EQ(randomizerBytes(), before);
}

TEST_F(NewHorizonsQuickStudyTest, ConnoisseurRejectsInvalidIndexAndNoAlternativeWithoutDrawOrUse)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	const auto before = randomizerBytes();
	const auto original = query->hlu;
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::rerollReply(original.skills.size())));
	EXPECT_EQ(randomizerBytes(), before);
	EXPECT_TRUE(stored().rerollAvailable);
	ASSERT_NO_FATAL_FAILURE(restrictPoolTo(original.skills));
	EXPECT_TRUE(rerollCandidates().empty());
	EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::rerollReply(0)));
	EXPECT_EQ(randomizerBytes(), before);
	EXPECT_EQ(stored().skills, original.skills);
	EXPECT_EQ(stored().perks, original.perks);
	EXPECT_FALSE(stored().rerollAvailable) << "the refusal tells the window that no other Skill is left";
}

TEST_F(NewHorizonsQuickStudyTest, ConnoisseurCanReplaceSecondCardWithoutChangingFirstOrPerks)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	ASSERT_GE(query->hlu.skills.size(), 2u);
	const auto held = query->hlu;
	ASSERT_TRUE(answerChoice(*gameHandler, query, newHorizonsLevelUp::rerollReply(1)));
	query = openLevelUp();
	ASSERT_NE(query, nullptr);
	EXPECT_EQ(query->hlu.skills[0], held.skills[0]);
	EXPECT_NE(query->hlu.skills[1], held.skills[1]);
	EXPECT_NE(query->hlu.skills[1], held.skills[0]);
	EXPECT_EQ(query->hlu.perks, held.perks);
	EXPECT_EQ(query->hlu.perkOfferSeed, held.perkOfferSeed);
}

TEST_F(NewHorizonsQuickStudyTest, CurrentLearningRewardsUseEnemyTotalExperienceAdditiveExperienceAndPermanentPrimaries)
{
	startGame();
	selectQuickStudy();
	setLearningRank(MasteryLevel::EXPERT);
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	perkStateFixture::editSelected(state, [&](auto & selected)
	{
		for(auto & choice : selected)
			if(choice.perkId == QUICK_STUDY)
				choice.perkId = "new-horizons:learning.duelLessons";
	});
	hero->applyPerkSelection({LEARNING_SKILL, "new-horizons:learning.philosopher"});
	hero->level = 1;
	hero->setExperience(600, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(hero->calculateXp(1000), 1550);
	EXPECT_EQ(hero->calculateXp(1000, 25), 1800);
	// Independent helper checks use isolated selected-perk projections below.
	EXPECT_EQ(newHorizonsLearning::duelLessonsExperience(hero, 20000), 2000);
	EXPECT_EQ(newHorizonsLearning::duelLessonsExperience(hero, 0), 0);
	EXPECT_EQ(newHorizonsLearning::duelLessonsExperience(hero, 20009), 2000);
	EXPECT_EQ(newHorizonsLearning::duelLessonsExperience(hero, -1), 0);
	EXPECT_EQ(newHorizonsLearning::combatExperience(hero, 1000, 20000), 3550);
	EXPECT_EQ(newHorizonsLearning::combatExperience(hero, std::numeric_limits<int64_t>::max(), 20000), std::numeric_limits<int64_t>::max());
	// Independent training projection uses a legal alternative Advanced choice.
	perkStateFixture::editSelected(state, [&](auto & selected)
	{
		for(auto & choice : selected)
			if(choice.perkId == "new-horizons:learning.duelLessons")
				choice.perkId = "new-horizons:learning.seasonedAdventurer";
	});
	EXPECT_EQ(newHorizonsLearning::trainingPrimaryReward(hero, Obj::LIBRARY_OF_ENLIGHTENMENT, 4), 5);
	EXPECT_EQ(newHorizonsLearning::trainingPrimaryReward(hero, Obj::GARDEN_OF_REVELATION, 1), 1);
	EXPECT_EQ(newHorizonsLearning::trainingPrimaryReward(hero, Obj::SCHOOL_OF_WAR, -4), -4);
	EXPECT_EQ(newHorizonsLearning::trainingPrimaryReward(hero, Obj::SWAN_POND, 4), 4);
	EXPECT_EQ(newHorizonsLearning::trainingPrimaryReward(hero, std::nullopt, 4), 4);
}

TEST_F(NewHorizonsQuickStudyTest, ProdigyDefersUntilCurrentChoiceThenGrantsExactlyThreeNormalLevelsPreservingRawProgress)
{
	startGame();
	hero->setHeroType(HeroTypeID(HeroTypeID::decode("core:thane")));
	selectQuickStudy();
	enableOptionalPolicy();
	auto growthRules = hero->getPrimaryGrowthRules();
	growthRules["extraGrowth"].Vector().clear();
	// Preserve the original +1/+1 Sage capture for the exact growth check.
	ASSERT_EQ(growthRules["revisedSpecialties"].Struct().erase("sageOfTheAges"), 1u);
	hero->replaceCapturedPrimaryGrowthRules(growthRules);
	setLearningRank(MasteryLevel::EXPERT);
	const auto query = openOptionalOffer(6);
	ASSERT_NE(query, nullptr);
	hero->setExperience(LIBRARY->heroh->reqExp(6) + 123, ChangeValueMode::ABSOLUTE);
	const auto before = hero->getPrimaryGrowthView()->base;
	const auto growth = hero->getPrimaryGrowthView()->profile.growth;
	ASSERT_TRUE(newHorizonsHeroes::hasSageOfTheAges(hero));
	ASSERT_EQ(newHorizonsHeroes::sageGrowth(*hero), (std::array<int, 4>{0, 0, 1, 1}));
	ASSERT_TRUE(acquireProdigyFromCurrentOffer());
	EXPECT_EQ(hero->level, 9); // All three levels are gained; their choices wait in order.
	EXPECT_EQ(hero->getChoices().count(), 3u);
	EXPECT_EQ(finishNormalChoices(), 3);
	EXPECT_EQ(hero->level, 9);
	EXPECT_EQ(hero->exp, LIBRARY->heroh->reqExp(9) + 123);
	EXPECT_TRUE(gameHandler->pendingProdigyLevels.empty());
	for(size_t i = 0; i < before.size(); ++i)
		EXPECT_EQ(hero->getPrimaryGrowthView()->base[i] - before[i], 3 * (growth[i] + (i >= 2 ? 1 : 0)));
	const auto experience = hero->exp;
	gameHandler->expGiven(hero);
	EXPECT_EQ(hero->level, 9);
	EXPECT_EQ(hero->exp, experience);
	EXPECT_FALSE(hasOpenQuestion(*gameHandler, hero->getOwner()));
	CMemorySerializer save;
	ASSERT_NO_THROW(save.oser & *gameState());
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	save.iser.loadingGamestate = true;
	save.iser.cb = restored.get();
	ASSERT_NO_THROW(save.iser & *restored);
	const auto * loaded = restored->getHero(hero->id);
	ASSERT_NE(loaded, nullptr);
	EXPECT_EQ(loaded->level, 9);
	EXPECT_EQ(loaded->exp, experience);
	EXPECT_TRUE(loaded->hasActivePerk(LEARNING_SKILL, "new-horizons:learning.prodigy"));
	GameHandlerTestServer loadedServer(restored, hero->getOwner());
	CGameHandler loadedHandler(loadedServer, restored);
	loadedHandler.expGiven(loaded);
	EXPECT_EQ(loaded->level, 9);
	EXPECT_FALSE(hasOpenQuestion(loadedHandler, loaded->getOwner()));
}

TEST_F(NewHorizonsQuickStudyTest, ProdigyDrainsAlreadyEarnedNaturalLevelsBeforeThreeBonusLevels)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	setLearningRank(MasteryLevel::EXPERT);
	const auto query = openOptionalOffer(6);
	ASSERT_NE(query, nullptr);
	hero->setExperience(LIBRARY->heroh->reqExp(8) + 75, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(acquireProdigyFromCurrentOffer());
	EXPECT_EQ(finishNormalChoices(), 5); // Two already earned, then exactly three Prodigy levels.
	EXPECT_EQ(hero->level, 11);
	EXPECT_EQ(hero->exp, LIBRARY->heroh->reqExp(11) + 75);
	EXPECT_TRUE(gameHandler->pendingProdigyLevels.empty());
}

TEST_F(NewHorizonsQuickStudyTest, ProdigyHonorsMapCapAndThaneReceivesEveryNormalSpecialtyGrowthEvent)
{
	startGame();
	hero->setHeroType(HeroTypeID(HeroTypeID::decode("core:thane")));
	selectQuickStudy();
	enableOptionalPolicy();
	setLearningRank(MasteryLevel::EXPERT);
	const auto query = openOptionalOffer(6);
	ASSERT_NE(query, nullptr);
	gameState()->getMap().levelLimit = 8;
	ASSERT_EQ(newHorizonsHeroes::sageGrowth(*hero), (std::array<int, 4>{0, 0, 2, 2}));
	const auto power = hero->getBasePrimarySkillValue(PrimarySkill::SPELL_POWER);
	const auto knowledge = hero->getBasePrimarySkillValue(PrimarySkill::KNOWLEDGE);
	ASSERT_TRUE(acquireProdigyFromCurrentOffer());
	EXPECT_EQ(finishNormalChoices(), 2);
	EXPECT_EQ(hero->level, 8);
	EXPECT_GE(hero->getBasePrimarySkillValue(PrimarySkill::SPELL_POWER) - power, 2);
	EXPECT_GE(hero->getBasePrimarySkillValue(PrimarySkill::KNOWLEDGE) - knowledge, 2);
	EXPECT_TRUE(gameHandler->pendingProdigyLevels.empty());
}

TEST_F(NewHorizonsQuickStudyTest, ConnoisseurPublishesNoAlternativeAsUnavailableWithoutDrawsOrQueryMutation)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	ASSERT_FALSE(query->hlu.skills.empty());
	const auto skills = query->hlu.skills;
	ASSERT_NO_FATAL_FAILURE(restrictPoolTo(skills));
	ASSERT_TRUE(rerollCandidates().empty());
	EXPECT_FALSE(newHorizonsLevelUp::canReroll(*gameHandler, *hero));
	const auto beforePrompt = randomizerBytes();
	const auto selections = hero->getPerkState().getSelected();
	const auto idCounter = gameHandler->QID;
	for(size_t index = 0; index < skills.size(); ++index)
	{
		EXPECT_FALSE(answerChoice(*gameHandler, query, newHorizonsLevelUp::rerollReply(index)));
		EXPECT_FALSE(server->offers.back().optionalRerollAvailable);
		EXPECT_EQ(server->offers.back().queryID, query->queryID);
		EXPECT_EQ(server->offers.back().replacesQueryID, query->queryID);
		EXPECT_TRUE(hero->getChoices().isCurrent(query->queryID));
		EXPECT_EQ(gameHandler->QID, idCounter);
		EXPECT_EQ(randomizerBytes(), beforePrompt);
		EXPECT_EQ(hero->getPerkState().getSelected(), selections);
		EXPECT_EQ(hero->level, 4);
		EXPECT_EQ(stored().skills, skills);
		EXPECT_TRUE(stored().perks.empty());
	}
}

TEST_F(NewHorizonsQuickStudyTest, SharedConnoisseurPoolExcludesBothCardsAndConsumesNoRng)
{
	startGame();
	selectQuickStudy();
	enableOptionalPolicy();
	const auto query = openOptionalOffer(4);
	ASSERT_NE(query, nullptr);
	ASSERT_EQ(query->hlu.skills.size(), 2u);
	const auto before = randomizerBytes();
	const auto pool = newHorizonsHeroes::connoisseurSkillCandidates(*gameState(), *hero, query->hlu.skills);
	EXPECT_EQ(pool, rerollCandidates());
	for(const auto skill : query->hlu.skills)
		EXPECT_FALSE(pool.contains(skill));
	auto reversed = query->hlu.skills;
	std::reverse(reversed.begin(), reversed.end());
	EXPECT_EQ(pool, newHorizonsHeroes::connoisseurSkillCandidates(*gameState(), *hero, reversed));
	EXPECT_EQ(randomizerBytes(), before);
}

TEST_F(NewHorizonsQuickStudyTest, SharedSkillEligibilityKeepsRankPerkAndSlotLimits)
{
	startGame();
	const SecondarySkill learning(SecondarySkill::decode(LEARNING_SKILL));
	EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), nullptr, learning));
	EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, SecondarySkill::NONE));
	ASSERT_EQ(hero->getSecSkillLevel(learning), MasteryLevel::NONE);
	EXPECT_TRUE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, learning));
	setLearningRank(MasteryLevel::BASIC);
	EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, learning));
	hero->applyPerkSelection({LEARNING_SKILL, MENTOR});
	EXPECT_TRUE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, learning));
	setLearningRank(MasteryLevel::EXPERT);
	EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, learning));
	setLearningRank(MasteryLevel::NONE);
	JsonNode oneSlot;
	oneSlot.Integer() = 1;
	gameState()->getMap().overrideGameSetting(EGameSettings::HEROES_SKILL_PER_HERO, oneSlot);
	EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, learning));
}

TEST_F(NewHorizonsQuickStudyTest, SharedSkillEligibilityKeepsOwnFactionMapGateAndRejectsForeignFaction)
{
	startGame();
	const auto & rules = hero->getPrimaryGrowthRules();
	const auto own = newHorizonsHeroes::factionSkill(rules, hero->getFactionID());
	const auto foreign = newHorizonsHeroes::factionSkill(rules, FactionID(FactionID::decode("core:tower")));
	ASSERT_TRUE(own);
	ASSERT_TRUE(foreign);
	ASSERT_NE(*own, *foreign);
	EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, *foreign));
	hero->setSecSkillLevel(*own, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(gameState()->isAllowed(*own));
	EXPECT_TRUE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, *own));
	gameState()->getMap().allowedAbilities.erase(*own);
	EXPECT_FALSE(newHorizonsHeroes::isValidLevelUpSkillChoice(*gameState(), hero, *own));
}

TEST_F(NewHorizonsQuickStudyTest, SharedConnoisseurPoolKeepsMapClassWeightAndCapturedExclusions)
{
	startGame();
	const SecondarySkill learning(SecondarySkill::decode(LEARNING_SKILL));
	const std::vector<SecondarySkill> offered;
	const auto pool = [&]() { return newHorizonsHeroes::connoisseurSkillCandidates(*gameState(), *hero, offered); };
	ASSERT_TRUE(pool().contains(learning));
	const auto before = randomizerBytes();
	gameState()->getMap().allowedAbilities.erase(learning);
	EXPECT_FALSE(pool().contains(learning));
	gameState()->getMap().allowedAbilities.insert(learning);
	auto rules = hero->getPrimaryGrowthRules();
	auto & weight = rules["skillOfferWeights"][LEARNING_SKILL];
	const auto positiveWeight = weight;
	weight.Integer() = 0;
	hero->replaceCapturedPrimaryGrowthRules(rules);
	EXPECT_FALSE(pool().contains(learning));
	weight = positiveWeight;
	JsonNode excluded;
	excluded.String() = LEARNING_SKILL;
	rules["excludedSkills"].Vector().push_back(excluded);
	hero->replaceCapturedPrimaryGrowthRules(rules);
	EXPECT_FALSE(pool().contains(learning));
	EXPECT_EQ(randomizerBytes(), before);
}
