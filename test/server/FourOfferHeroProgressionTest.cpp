/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/ScopeGuard.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/bonuses/NativeBonusGraphAccess.h"
#include "../../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../../lib/entities/hero/NewHorizonsPerkOperation.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGMarket.h"
#include "../../lib/mapObjects/CRewardableObject.h"
#include "../../lib/rewardable/Info.h"
#include "../../lib/rewardable/Reward.h"
#include "../../lib/serializer/CLoadFile.h"
#include "../../lib/serializer/CSaveFile.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/TurnTimerHandler.h"
#include "../../server/battles/BattleProcessor.h"
#include "../../server/processors/HeroPoolProcessor.h"
#include "../../server/processors/PlayerMessageProcessor.h"
#include "../../server/processors/TurnOrderProcessor.h"
#include "../HeroLevelUpTestReplies.h"
#include "../../server/queries/QueriesProcessor.h"
#include <algorithm>
#include <map>
#include <string_view>
#include <boost/filesystem/operations.hpp>

namespace fourOfferHeroProgressionTest
{

namespace
{
using namespace newHorizonsHeroes;
constexpr PlayerColor HUMAN(0);

SecondarySkill skill(const char * identity) { return SecondarySkill(SecondarySkill::decode(identity)); }

class SkillTeachingObject : public CRewardableObject
{
public:
	using CRewardableObject::CRewardableObject;
	using Rewardable::Interface::grantRewardBeforeLevelup;
};

class FourOfferHeroProgressionTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		// Four-offer progression used skills-only starts, before Cuthbert's third Skill.
		auto development = JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
		auto & starts = development["startingSkills"];
		starts["startingPerksPolicyVersion"].Integer() = 3;
		starts.Struct().erase("startingPerkProfiles");
		auto & cuthbert = starts["startingDevelopmentProfiles"]["core:cuthbert"]["skills"].Vector();
		ASSERT_EQ(cuthbert.size(), 3u);
		cuthbert.pop_back();
		cuthbert.back()["skill"].String() = "new-horizons:spellcraft";
		development.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, development);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
		auto perks = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
		perks.Struct().erase("unifiedSkillProgressionVersion");
		perks["fourOfferProgressionVersion"].Integer() = 1;
		perks["perkProgressionPolicyVersion"].Integer() = 2;
		perks.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
	}
	void prepare(bool earnedBaseline = true, const char * identity = "core:orrin")
	{
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36, false).playerActive(HUMAN)
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(identity)), HUMAN)
			.heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(map));
		hero = findHeroByOwner(HUMAN);
		ASSERT_NE(hero, nullptr);
		ASSERT_TRUE(usesFourOfferProgression(hero->getPerkState().getRules()));
		ASSERT_TRUE(hero->getPerkState().getSelected().empty());
		if(earnedBaseline)
		{
			// The existing transaction cases start from an explicitly earned Basic
			// perk in each known Skill. Fresh creation itself grants none.
			for(const auto & [parent, rank] : hero->secSkills)
			{
				const auto pool = hero->getPerkState().candidatesForSkillTier(SecondarySkill::encode(parent.getNum()), 1);
				ASSERT_FALSE(pool.empty());
				hero->applyPerkSelection(pool.front().selection);
			}
		}
		server = std::make_unique<GameHandlerTestServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		handler->randomizer->setSeed(1337);
		handler->onAdvInterfaceReady(HUMAN);
		ASSERT_FALSE(current());
	}
	void TearDown() override
	{
		handler.reset();
		server.reset();
		TinyMapGameTest::TearDown();
	}
	std::shared_ptr<OpenHeroChoice> current() const
	{
		return openLevelUp(*handler, HUMAN);
	}
	void gainLevel()
	{
		handler->giveExperienceWithoutLevelUp(hero, LIBRARY->heroh->reqExp(hero->level + 1) - hero->exp);
		handler->expGiven(hero);
		ASSERT_TRUE(current());
	}
	void onlyAuthorityWithBasicPerk()
	{
		const auto initial = hero->secSkills;
		for(const auto & [known, rank] : initial) handler->changeSecSkill(hero, known, 0, ChangeValueMode::ABSOLUTE);
		const auto authority = skill("new-horizons:authority");
		handler->changeSecSkill(hero, authority, 1, ChangeValueMode::ABSOLUTE);
		const auto pool = PerkSelectionOperation(hero->getPerkState()).eligibleCandidates("new-horizons:authority", 1);
		ASSERT_FALSE(pool.empty());
		hero->applyPerkSelection(pool.front().selection);
	}
	FourOfferPerkGroups groups(const FourOfferProgressionOffer & offer) const
	{
		return fourOfferPerkGroups(offer, fourOfferCandidates(*gameState(), *hero));
	}
	std::array<int, GameConstants::PRIMARY_SKILLS> primary() const
	{
		std::array<int, GameConstants::PRIMARY_SKILLS> result{};
		for(size_t index = 0; index < result.size(); ++index)
			result[index] = hero->getBasePrimarySkillValue(PrimarySkill(index));
		return result;
	}
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;
	CGHeroInstance * hero = nullptr;
};
}

TEST_F(FourOfferHeroProgressionTest, FreshEllesharLevelTwoOffersKeepSkillAndPerkSlotsAndTenToEightWeights)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, "core:elleshar"));
	ASSERT_EQ(hero->secSkills.size(), 2);
	const auto sylvan = skill("new-horizons:sylvanLuck");
	const auto wisdom = skill("new-horizons:wisdom");
	EXPECT_EQ(hero->getSecSkillLevel(sylvan), 1);
	EXPECT_EQ(hero->getSecSkillLevel(wisdom), 1);
	EXPECT_TRUE(hero->getPerkState().getSelected().empty());
	EXPECT_FALSE(current());
	const auto candidates = fourOfferCandidates(*gameState(), *hero);
	for(const auto & candidate : candidates)
		if(candidate.rank > 0)
		{
			EXPECT_FALSE(candidate.skillEligible);
			EXPECT_EQ(candidate.perks.size(), 4);
			EXPECT_EQ(candidate.weight, candidate.skill == sylvan ? 10 : 8);
		}
	std::map<std::string, int> selected;
	for(int ticket = 0; ticket < 18; ++ticket)
	{
		int draw = 0;
		const auto offer = prepareFourOfferProgression(candidates, [&](const std::vector<int> & weights)
		{
			if(draw++ != 1) return size_t{0};
			EXPECT_EQ(weights.size(), 2);
			int remaining = ticket;
			for(size_t index = 0; index < weights.size(); ++index)
			{
				if(remaining < weights[index]) return index;
				remaining -= weights[index];
			}
			throw std::runtime_error("Fresh Elleshar perk ticket outside weight domain");
		});
		EXPECT_EQ(draw, 3); // New Skill, primary perk parent, remaining perk parent.
		EXPECT_EQ(offer.skills[0], SecondarySkill::NONE);
		EXPECT_EQ(offer.targetRanks[0], 0);
		ASSERT_NE(offer.skills[1], SecondarySkill::NONE);
		EXPECT_EQ(hero->getSecSkillLevel(offer.skills[1]), 0);
		EXPECT_EQ(offer.targetRanks[1], 1);
		EXPECT_NE(offer.perkSkills[0], offer.perkSkills[1]);
		const auto pools = fourOfferPerkGroups(offer, candidates);
		EXPECT_EQ(pools[0].size(), 4);
		EXPECT_EQ(pools[1].size(), 4);
		++selected[offer.perkSkills[0]];
	}
	EXPECT_EQ(selected["new-horizons:sylvanLuck"], 10);
	EXPECT_EQ(selected["new-horizons:wisdom"], 8);
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	EXPECT_EQ(query->hlu.fourOffers.skills[0], SecondarySkill::NONE);
	EXPECT_FALSE(isValidReply(*handler, *query, 0));
	EXPECT_TRUE(isValidReply(*handler, *query, 1));
	const auto pool = groups(query->hlu.fourOffers);
	ASSERT_EQ(pool[0].size(), 4);
	ASSERT_EQ(pool[1].size(), 4);
	const auto ranks = hero->secSkills;
	const auto reply = fourOfferPerkReply(query->hlu.fourOffers, hero->getPerkState(), 0, pool[0].front().selection.perkId);
	ASSERT_TRUE(answerChoice(*handler, query, reply));
	EXPECT_EQ(hero->secSkills, ranks);
	EXPECT_EQ(hero->getPerkState().getSelected().size(), 1);
	EXPECT_EQ(hero->level, 2);
	EXPECT_FALSE(current());
}

TEST_F(FourOfferHeroProgressionTest, SkillChoiceConsumesTheLevelWithoutGrantingAPerk)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto acquired = hero->getPerkState().getSelected();
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	const auto offered = query->hlu.fourOffers.skills[0];
	ASSERT_NE(offered, SecondarySkill::NONE);
	const int oldRank = hero->getSecSkillLevel(offered);
	const auto afterGrowth = primary();
	EXPECT_EQ(hero->level, 2);
	EXPECT_FALSE(isValidReply(*handler, *query, -1));
	ASSERT_TRUE(answerChoice(*handler, query, 0));
	EXPECT_EQ(hero->getSecSkillLevel(offered), oldRank + 1);
	EXPECT_EQ(hero->getPerkState().getSelected(), acquired);
	EXPECT_EQ(primary(), afterGrowth);
	EXPECT_FALSE(current());
	EXPECT_TRUE(hero->getChoices().empty());
	EXPECT_FALSE(answerChoice(*handler, query, 0));
}

TEST_F(FourOfferHeroProgressionTest, PerkChoiceConsumesTheLevelWithoutGrantingASkillRank)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	// A completed Basic tier has no further perk group until the Skill advances.
	handler->changeSecSkill(hero, skill("new-horizons:authority"), 1, ChangeValueMode::ABSOLUTE);
	const auto ranks = hero->secSkills;
	const auto acquired = hero->getPerkState().getSelected().size();
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	const auto pool = groups(query->hlu.fourOffers);
	ASSERT_FALSE(pool[0].empty());
	const auto selected = pool[0].front();
	const auto reply = fourOfferPerkReply(query->hlu.fourOffers, hero->getPerkState(), 0, selected.selection.perkId);
	ASSERT_TRUE(answerChoice(*handler, query, reply));
	EXPECT_EQ(hero->secSkills, ranks);
	EXPECT_EQ(hero->getPerkState().getSelected().size(), acquired + 1);
	EXPECT_TRUE(hero->getPerkState().hasSelection(selected.selection.skillId, selected.selection.perkId));
	EXPECT_FALSE(current());
}

TEST_F(FourOfferHeroProgressionTest, ExplicitExternalRanksBypassPrerequisitesAndNeverBackfillPerks)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto authority = skill("new-horizons:authority");
	ASSERT_EQ(hero->getSecSkillLevel(authority), 0);
	const auto selected = hero->getPerkState().getSelected();
	handler->changeSecSkill(hero, authority, 1, ChangeValueMode::ABSOLUTE);
	EXPECT_THROW(handler->levelUpHero(hero, authority), std::runtime_error);
	handler->changeSecSkill(hero, authority, 3, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(hero->getSecSkillLevel(authority), 3);
	EXPECT_EQ(hero->getPerkState().getSelected(), selected);
	EXPECT_FALSE(current());
	EXPECT_TRUE(hero->getChoices().empty());
	const auto offered = handler->randomizer->rollFourOfferProgression(hero);
	const auto pools = groups(offered);
	ASSERT_EQ(pools[0].size(), 4);
	for(const auto & candidate : pools[0])
	{
		EXPECT_EQ(candidate.selection.skillId, "new-horizons:authority");
		EXPECT_EQ(candidate.requiredRank, 1);
	}
}

TEST_F(FourOfferHeroProgressionTest, CompletedBasicHasNoPerkGroupAndForgedDuplicateTierSpendsNothing)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(onlyAuthorityWithBasicPerk());
	const auto completeBasic = handler->randomizer->rollFourOfferProgression(hero);
	EXPECT_TRUE(completeBasic.perkSkills[0].empty());
	EXPECT_TRUE(completeBasic.perkSkills[1].empty());
	handler->changeSecSkill(hero, skill("new-horizons:authority"), 2, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	const auto pool = groups(query->hlu.fourOffers);
	ASSERT_EQ(pool[0].size(), 4);
	for(const auto & candidate : pool[0]) EXPECT_EQ(candidate.requiredRank, 2);
	const auto & rows = hero->getPerkState().getRules()["skills"]["new-horizons:authority"]["perks"].Vector();
	const auto duplicateTier = std::find_if(rows.begin(), rows.end(), [&](const auto & row)
	{
		return row["requires"].String() == "basic"
			&& !hero->getPerkState().hasSelection("new-horizons:authority", row["id"].String());
	});
	ASSERT_NE(duplicateTier, rows.end());
	const auto reply = fourOfferPerkReply(query->hlu.fourOffers, hero->getPerkState(), 0, (*duplicateTier)["id"].String());
	const auto ranks = hero->secSkills;
	const auto selected = hero->getPerkState().getSelected();
	const auto resources = gameState()->getPlayerState(HUMAN)->resources;
	const auto experience = hero->exp;
	const auto level = hero->level;
	const auto attributes = primary();
	CMemorySerializer rngBefore, rngAfter;
	rngBefore.oser & *handler->randomizer;
	EXPECT_FALSE(isValidReply(*handler, *query, reply));
	EXPECT_FALSE(answerChoice(*handler, query, reply));
	rngAfter.oser & *handler->randomizer;
	EXPECT_EQ(rngBefore.extractBuffer(), rngAfter.extractBuffer());
	ASSERT_TRUE(current());
	EXPECT_EQ(current()->queryID, query->queryID);
	EXPECT_EQ(current()->hlu.fourOffers, query->hlu.fourOffers);
	EXPECT_EQ(hero->secSkills, ranks);
	EXPECT_EQ(hero->getPerkState().getSelected(), selected);
	EXPECT_EQ(gameState()->getPlayerState(HUMAN)->resources, resources);
	EXPECT_EQ(hero->exp, experience);
	EXPECT_EQ(hero->level, level);
	EXPECT_EQ(primary(), attributes);
	EXPECT_EQ(hero->getChoices().count(), 1u);
}

TEST_F(FourOfferHeroProgressionTest, TeacherRewardGrantsBasicOrExplicitUpgradeWithoutAPerkPrompt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto authority = skill("new-horizons:authority");
	const auto acquired = hero->getPerkState().getSelected();
	SkillTeachingObject teacher(gameState().get());
	teacher.ID = MapObjectID::WITCH_HUT;
	Rewardable::VisitInfo reward;
	reward.reward.secondary[authority] = 1;
	teacher.grantRewardBeforeLevelup(*handler, reward, hero);
	EXPECT_EQ(hero->getSecSkillLevel(authority), 1);
	EXPECT_FALSE(current());
	EXPECT_EQ(hero->getPerkState().getSelected(), acquired);
	// The generic teacher's explicit +1 reward may improve a known Skill.
	// No new "visit a known Skill" upgrade behavior is introduced here.
	teacher.grantRewardBeforeLevelup(*handler, reward, hero);
	EXPECT_EQ(hero->getSecSkillLevel(authority), 2);
	EXPECT_FALSE(current());
	EXPECT_EQ(hero->getPerkState().getSelected(), acquired);
	EXPECT_EQ(hero->level, 1);
}

TEST_F(FourOfferHeroProgressionTest, UniversityPurchaseChargesItsExistingPriceAndGrantsOnlyBasic)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto authority = skill("new-horizons:authority");
	CGUniversity university(gameState().get());
	university.skills.emplace_back(authority);
	const auto acquired = hero->getPerkState().getSelected();
	const auto price = newHorizonsUniversity::tuition(&university, gameState()->getMagicRules(), gameState()->getSettings());
	handler->giveResources(HUMAN, price * 2);
	const auto before = gameState()->getPlayerState(HUMAN)->resources;
	ASSERT_TRUE(handler->buySecSkill(&university, hero, authority));
	EXPECT_EQ(hero->getSecSkillLevel(authority), 1);
	EXPECT_EQ(gameState()->getPlayerState(HUMAN)->resources, before - price);
	EXPECT_EQ(hero->getPerkState().getSelected(), acquired);
	EXPECT_FALSE(current());
	EXPECT_EQ(hero->level, 1);
	EXPECT_FALSE(handler->buySecSkill(&university, hero, authority));
	EXPECT_EQ(hero->getSecSkillLevel(authority), 1);
	EXPECT_EQ(gameState()->getPlayerState(HUMAN)->resources, before - price);
}

TEST_F(FourOfferHeroProgressionTest, ZeroWeightExternalSkillHasPerksButNeverOrdinarySkillOffers)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto wisdom = skill("new-horizons:wisdom");
	ASSERT_EQ(skillOfferWeight(hero->getPrimaryGrowthRules(), wisdom).value_or(-1), 0);
	handler->changeSecSkill(hero, wisdom, 1, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(hero->getSecSkillLevel(wisdom), 1);
	const auto pool = fourOfferCandidates(*gameState(), *hero);
	const auto entry = std::find_if(pool.begin(), pool.end(), [wisdom](const auto & candidate) { return candidate.skill == wisdom; });
	ASSERT_NE(entry, pool.end());
	EXPECT_EQ(entry->weight, 0);
	EXPECT_FALSE(entry->skillEligible);
	EXPECT_EQ(entry->perks.size(), 4);
	hero->applyPerkSelection(entry->perks.front().selection);
	EXPECT_TRUE(hero->getPerkState().canAdvanceSkillNormally("new-horizons:wisdom", 1));
	const auto eligibleAfterPerk = fourOfferCandidates(*gameState(), *hero);
	const auto retained = std::find_if(eligibleAfterPerk.begin(), eligibleAfterPerk.end(), [wisdom](const auto & candidate)
		{ return candidate.skill == wisdom; });
	// With its Basic perk filled the Skill offers nothing at all.
	EXPECT_TRUE(retained == eligibleAfterPerk.end() || (!retained->skillEligible && retained->perks.empty()));
	EXPECT_EQ(skillOfferWeight(hero->getPrimaryGrowthRules(), wisdom).value_or(-1), 0);
	EXPECT_FALSE(current());
}

TEST_F(FourOfferHeroProgressionTest, UniversityCanTeachDistinctSchoolsUntilCapacityWithoutPerksOrExtraPayment)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CGUniversity university(gameState().get());
	const auto light = skill("new-horizons:lightMagic");
	const auto nature = skill("new-horizons:natureMagic");
	const auto havoc = skill("new-horizons:havocMagic");
	university.skills = {TradeItemBuy(light), TradeItemBuy(nature), TradeItemBuy(havoc)};
	const auto price = newHorizonsUniversity::tuition(&university, gameState()->getMagicRules(), gameState()->getSettings());
	handler->giveResources(HUMAN, price * 6);
	const auto before = gameState()->getPlayerState(HUMAN)->resources;
	const auto perks = hero->getPerkState().getSelected();
	ASSERT_TRUE(handler->buySecSkill(&university, hero, light));
	ASSERT_TRUE(handler->buySecSkill(&university, hero, nature));
	EXPECT_EQ(gameState()->getPlayerState(HUMAN)->resources, before - price * 2);
	EXPECT_EQ(hero->getPerkState().getSelected(), perks);
	EXPECT_FALSE(current());
	for(const auto * identity : {"new-horizons:authority", "new-horizons:armorer", "new-horizons:offense", "new-horizons:luck"})
		handler->changeSecSkill(hero, skill(identity), 1, ChangeValueMode::ABSOLUTE);
	ASSERT_FALSE(hero->canLearnSkill());
	EXPECT_FALSE(handler->buySecSkill(&university, hero, havoc));
	EXPECT_EQ(hero->getSecSkillLevel(havoc), 0);
	EXPECT_EQ(gameState()->getPlayerState(HUMAN)->resources, before - price * 2);
	EXPECT_EQ(hero->getPerkState().getSelected(), perks);
}

TEST_F(FourOfferHeroProgressionTest, ForeignFactionSkillCannotLeakIntoAnyOffer)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto necromancy = skill("new-horizons:necromancy");
	handler->changeSecSkill(hero, necromancy, 1, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(hero->getSecSkillLevel(necromancy), 0);
	// Even an exceptional authored state must not leak a foreign perk pool.
	hero->setSecSkillLevel(necromancy, 2, ChangeValueMode::ABSOLUTE);
	const auto pool = fourOfferCandidates(*gameState(), *hero);
	EXPECT_TRUE(std::none_of(pool.begin(), pool.end(), [necromancy](const auto & candidate) { return candidate.skill == necromancy; }));
	handler->changeSecSkill(hero, necromancy, 1, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(hero->getSecSkillLevel(necromancy), 1);
	handler->changeSecSkill(hero, necromancy, 0, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(hero->getSecSkillLevel(necromancy), 0);
}

TEST_F(FourOfferHeroProgressionTest, InspectingAndReopeningHeldOfferConsumesNoRandomDraw)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto expected = current()->hlu.fourOffers;
	CMemorySerializer before;
	before.oser & *handler->randomizer;
	for(int repeat = 0; repeat < 5; ++repeat)
	{
		handler->onAdvInterfaceReady(HUMAN);
		handler->resumeHeroProgression(HUMAN);
		const auto query = current();
		ASSERT_TRUE(query);
		ASSERT_TRUE(handler->heroChoiceReply(choiceReply(*query, std::nullopt))) << "closing the window decides nothing";
		EXPECT_TRUE(isValidReply(*handler, *query, 0));
		EXPECT_EQ(query->hlu.fourOffers, expected);
	}
	CMemorySerializer after;
	after.oser & *handler->randomizer;
	EXPECT_EQ(before.extractBuffer(), after.extractBuffer());
	EXPECT_EQ(hero->level, 2);
}

TEST_F(FourOfferHeroProgressionTest, ExhaustedDevelopmentStillAdvancesPrimaryAttributesOnce)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto starting = hero->secSkills;
	for(const auto & [known, rank] : starting) handler->changeSecSkill(hero, known, 0, ChangeValueMode::ABSOLUTE);
	for(const auto * identity : {"new-horizons:authority", "new-horizons:offense", "new-horizons:armorer",
		"new-horizons:archery", "new-horizons:command", "new-horizons:discipline", "new-horizons:recruitment", "new-horizons:luck"})
	{
		const auto parent = skill(identity);
		handler->changeSecSkill(hero, parent, 3, ChangeValueMode::ABSOLUTE);
		for(int tier = 1; tier <= 3; ++tier)
		{
			if(hero->getPerkState().hasPerkForTier(identity, tier)) continue;
			const auto pool = PerkSelectionOperation(hero->getPerkState()).eligibleCandidates(identity, 3);
			const auto candidate = std::find_if(pool.begin(), pool.end(), [tier](const auto & row) { return row.requiredRank == tier; });
			ASSERT_NE(candidate, pool.end());
			hero->applyPerkSelection(candidate->selection);
		}
	}
	ASSERT_FALSE(hero->canLearnSkill());
	const auto ranks = hero->secSkills;
	const auto perks = hero->getPerkState().getSelected();
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	EXPECT_TRUE(query->hlu.fourOffers.empty());
	EXPECT_TRUE(isValidReply(*handler, *query, 0));
	EXPECT_FALSE(isValidReply(*handler, *query, 1));
	const auto growth = primary();
	ASSERT_TRUE(answerChoice(*handler, query, 0));
	EXPECT_FALSE(current());
	EXPECT_EQ(hero->level, 2);
	EXPECT_EQ(hero->secSkills, ranks);
	EXPECT_EQ(hero->getPerkState().getSelected(), perks);
	EXPECT_EQ(primary(), growth);
}

TEST_F(FourOfferHeroProgressionTest, ExternalRankAfterExperiencePreservesGroupsAndUnlocksAllLivePerks)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(onlyAuthorityWithBasicPerk());
	handler->changeSecSkill(hero, skill("new-horizons:authority"), 2, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	const auto issued = query->hlu.fourOffers;
	const auto authority = skill("new-horizons:authority");
	ASSERT_EQ(issued.skills[0], SecondarySkill::NONE); // The Advanced perk comes before Expert.
	ASSERT_EQ(issued.perkSkills[0], "new-horizons:authority");
	ASSERT_EQ(groups(issued)[0].size(), 4);
	CMemorySerializer before;
	before.oser & *handler->randomizer;
	// Native scripted/reward continuations can grant a Skill after an XP
	// action exposed the query; received-input blocking does not stop them.
	handler->changeSecSkill(hero, authority, 3, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(isValidReply(*handler, *query, 0));
	EXPECT_EQ(current()->hlu.fourOffers, issued);
	const auto live = groups(issued);
	ASSERT_EQ(live[0].size(), 4);
	for(const auto & perk : live[0]) EXPECT_EQ(perk.requiredRank, 2);
	const auto advanced = std::find_if(live[0].begin(), live[0].end(), [](const auto & perk) { return perk.requiredRank == 2; });
	ASSERT_NE(advanced, live[0].end());
	const auto reply = fourOfferPerkReply(issued, hero->getPerkState(), 0, advanced->selection.perkId);
	EXPECT_TRUE(isValidReply(*handler, *query, reply));
	CMemorySerializer after;
	after.oser & *handler->randomizer;
	EXPECT_EQ(before.extractBuffer(), after.extractBuffer());
	const auto acquired = hero->getPerkState().getSelected().size();
	ASSERT_TRUE(answerChoice(*handler, query, reply));
	EXPECT_EQ(hero->getSecSkillLevel(authority), 3);
	EXPECT_EQ(hero->getPerkState().getSelected().size(), acquired + 1);
}

TEST_F(FourOfferHeroProgressionTest, AllHeldChoicesBecomingUnavailableDrawTheOfferAgain)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(onlyAuthorityWithBasicPerk());
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	const auto held = query->hlu.fourOffers;
	ASSERT_NE(held.skills[1], SecondarySkill::NONE);
	handler->changeSecSkill(hero, held.skills[0], 3, ChangeValueMode::ABSOLUTE);
	handler->changeSecSkill(hero, held.skills[1], 1, ChangeValueMode::ABSOLUTE);
	for(int tier = 2; tier <= 3; ++tier)
	{
		const auto pool = PerkSelectionOperation(hero->getPerkState()).eligibleCandidates("new-horizons:authority", 3);
		const auto perk = std::find_if(pool.begin(), pool.end(), [tier](const auto & candidate) { return candidate.requiredRank == tier; });
		ASSERT_NE(perk, pool.end());
		hero->applyPerkSelection(perk->selection);
	}
	EXPECT_TRUE(legalFourOfferReplies(held, hero->getPerkState(), fourOfferCandidates(*gameState(), *hero)).empty());
	EXPECT_FALSE(answerChoice(*handler, query, 0)) << "none of the held choices is left";
	const auto redrawn = current();
	ASSERT_TRUE(redrawn) << "the level keeps a choice";
	const auto legal = legalFourOfferReplies(redrawn->hlu.fourOffers, hero->getPerkState(), fourOfferCandidates(*gameState(), *hero));
	ASSERT_FALSE(legal.empty());
	EXPECT_EQ(redrawn->hlu.offerSeed, query->hlu.offerSeed);
	const auto ranks = hero->secSkills;
	const auto acquired = hero->getPerkState().getSelected();
	ASSERT_TRUE(answerChoice(*handler, redrawn, legal.front()));
	EXPECT_TRUE(hero->secSkills != ranks || hero->getPerkState().getSelected() != acquired);
	EXPECT_EQ(hero->level, 2);
	EXPECT_FALSE(current());
}

TEST_F(FourOfferHeroProgressionTest, PendingGroupsAndRandomStreamSurviveNativeSaveLoad)
{
	NativeBonusGraphAccess graphAccess;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(onlyAuthorityWithBasicPerk());
	handler->changeSecSkill(hero, skill("new-horizons:authority"), 2, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	handler->changeSecSkill(hero, skill("new-horizons:authority"), 3, ChangeValueMode::ABSOLUTE);
	const auto original = current()->hlu;
	const auto originalPools = groups(original.fourOffers);
	ASSERT_FALSE(originalPools[0].empty());
	const auto advanced = std::find_if(originalPools[0].begin(), originalPools[0].end(), [](const auto & perk) { return perk.requiredRank == 2; });
	ASSERT_NE(advanced, originalPools[0].end());
	const auto reply = fourOfferPerkReply(original.fourOffers, hero->getPerkState(), 0, advanced->selection.perkId);
	const auto ranks = hero->secSkills;
	const auto selected = hero->getPerkState().getSelected();
	const auto attributes = primary();
	map()->registerMapStrings();
	const auto directory = boost::filesystem::temp_directory_path() / boost::filesystem::unique_path("nh-four-offer-%%%%%%%%");
	boost::filesystem::create_directory(directory);
	const auto cleanup = vstd::makeScopeGuard([&]() { boost::filesystem::remove_all(directory); });
	const auto path = directory / "pending.vsgm1";
	{
		CSaveFile file;
		gameState()->saveGame(file);
		file.save(*handler);
		ASSERT_LT(file.currentContent().size(), 64u * 1024u * 1024u);
		file.write(path);
	}
	auto restoredWorld = std::make_shared<CGameState>();
	restoredWorld->preInit(LIBRARY);
	GameHandlerTestServer restoredServer(restoredWorld, HUMAN);
	CGameHandler restoredHandler(restoredServer, restoredWorld);
	{
		CLoadFile file(path, restoredWorld.get());
		restoredWorld->loadGame(file);
		file.load(restoredHandler);
		ASSERT_TRUE(file.atEnd());
	}
	const StartInfo resumedOptions = *restoredWorld->getStartInfo();
	restoredWorld->updateOnLoad(resumedOptions);
	auto * restoredHero = restoredWorld->getHero(hero->id);
	ASSERT_NE(restoredHero, nullptr);
	EXPECT_EQ(restoredHero->getPerkState().getSelected(), selected);
	EXPECT_EQ(restoredHero->secSkills, ranks);
	CMemorySerializer sourceRng, restoredRng;
	sourceRng.oser & *handler->randomizer;
	restoredRng.oser & *restoredHandler.randomizer;
	EXPECT_EQ(sourceRng.extractBuffer(), restoredRng.extractBuffer());
	restoredHandler.onAdvInterfaceReady(HUMAN);
	const auto restored = openLevelUp(restoredHandler, HUMAN);
	ASSERT_TRUE(restored);
	EXPECT_EQ(restored->hlu.fourOffers, original.fourOffers);
	EXPECT_FALSE(isValidReply(restoredHandler, *restored, 0));
	EXPECT_EQ(restoredHero->level, 2);
	EXPECT_EQ(restored->queryID, original.queryID) << "the choice is saved with its number";
	ASSERT_TRUE(answerChoice(restoredHandler, restored, reply));
	EXPECT_EQ(restoredHero->getPerkState().getSelected().size(), selected.size() + 1);
	EXPECT_EQ(restoredHero->secSkills, ranks);
	EXPECT_EQ(restoredHero->level, 2);
	EXPECT_TRUE(restoredHero->getChoices().empty());
	EXPECT_FALSE(answerChoice(restoredHandler, restored, reply));
	for(size_t index = 0; index < attributes.size(); ++index)
		EXPECT_EQ(restoredHero->getBasePrimarySkillValue(PrimarySkill(index)), attributes[index]);
}

TEST_F(FourOfferHeroProgressionTest, ConnoisseurRerollPreservesOtherThreeFixedOffers)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(onlyAuthorityWithBasicPerk());
	for(const auto * identity : {"new-horizons:authority", "new-horizons:learning"})
	{
		handler->changeSecSkill(hero, skill(identity), 2, ChangeValueMode::ABSOLUTE);
		if(std::string_view(identity) == "new-horizons:learning")
		{
			const auto basic = PerkSelectionOperation(hero->getPerkState()).eligibleCandidates(identity, 1);
			ASSERT_FALSE(basic.empty());
			hero->applyPerkSelection(basic.front().selection);
		}
		const auto pool = PerkSelectionOperation(hero->getPerkState()).eligibleCandidates(identity, 2);
		const auto advanced = std::find_if(pool.begin(), pool.end(), [identity](const auto & candidate)
		{
			return candidate.requiredRank == 2 && (std::string_view(identity) != "new-horizons:learning"
				|| candidate.selection.perkId == "new-horizons:learning.connoisseur");
		});
		ASSERT_NE(advanced, pool.end());
		hero->applyPerkSelection(advanced->selection);
	}
	ASSERT_NO_FATAL_FAILURE(gainLevel());
	const auto query = current();
	ASSERT_TRUE(query->hlu.optionalRerollAvailable);
	const auto held = query->hlu.fourOffers;
	const auto attributes = primary();
	const auto acquired = hero->getPerkState().getSelected();
	ASSERT_TRUE(answerChoice(*handler, query, newHorizonsLevelUp::rerollReply(0)));
	const auto replacement = current()->hlu.fourOffers;
	EXPECT_NE(replacement.skills[0], held.skills[0]);
	EXPECT_EQ(replacement.targetRanks[0], 3);
	EXPECT_EQ(replacement.skills[1], held.skills[1]);
	EXPECT_EQ(replacement.targetRanks[1], held.targetRanks[1]);
	EXPECT_EQ(replacement.perkSkills, held.perkSkills);
	EXPECT_EQ(hero->getPerkState().getSelected(), acquired);
	EXPECT_EQ(primary(), attributes);
	CMemorySerializer before, after;
	before.oser & *handler->randomizer;
	EXPECT_FALSE(answerChoice(*handler, query, newHorizonsLevelUp::rerollReply(0))) << "the replaced cards";
	EXPECT_FALSE(answerChoice(*handler, current(), newHorizonsLevelUp::rerollReply(0))) << "a second reroll";
	after.oser & *handler->randomizer;
	EXPECT_EQ(before.extractBuffer(), after.extractBuffer());
	EXPECT_EQ(hero->level, 2);
}
}
