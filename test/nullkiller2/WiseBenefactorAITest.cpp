/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "nullkiller2/NullkillerTest.h"
#include "AI/Nullkiller2/Engine/ConfluxAdventureRewards.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "AI/Nullkiller2/Engine/PriorityEvaluator.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CRewardableObject.h"
#include "lib/spells/CSpell.h"
#include "lib/spells/CSpellHandler.h"
#include "lib/GameLibrary.h"
#include <limits>

class WiseBenefactorAI : public NullkillerTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		NullkillerTest::mapLoaded(loaded);
		// Wise Benefactor is retired (2026-12-08); a capture made before then still plays it.
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		heroes["revisedSpecialties"].Struct().erase("ancientTomes");
		heroes["revisedSpecialties"]["wiseBenefactor"]["goldPerSpellLevel"].Integer() = 250;
		heroes["revisedSpecialties"]["wiseBenefactor"]["goldBonusPercentPerLevel"].Integer() = 5;
		heroes.setOverrideFlag(true); // Replace, rather than merge over, the installed rules.
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:gelare")), PlayerColor(0))
			.hero({24, 24, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0));
		startWithMap(std::move(builder));
		gelare = findHeroAt({5, 5, 0});
		other = findHeroAt({24, 24, 0});
		ASSERT_TRUE(gelare && other);
		const auto havoc = SecondarySkill(SecondarySkill::decode("new-horizons:havocMagic"));
		gelare->removeSpellFromSpellbook(spell);
		gelare->level = 1;
		gelare->setSecSkillLevel(havoc, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		ASSERT_TRUE(gelare->canLearnSpell(spell.toSpell(), true));
		revealMap(PlayerColor(0));
		gateway = makeGateway(PlayerColor(0));
	}
	CGHeroInstance * gelare = nullptr;
	CGHeroInstance * other = nullptr;
	const SpellID spell{SpellID::FIREBALL};
	std::unique_ptr<NK2AI::AIGateway> gateway;
};

TEST_F(WiseBenefactorAI, ShrineGoldRequiresAnEligibleNewSpellAndOnlyBenefitsGelare)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CRewardableObject shrine(gameState().get());
	shrine.ID = Obj::SHRINE_OF_MAGIC_INCANTATION;
	shrine.tempOwner = PlayerColor::NEUTRAL;
	Rewardable::VisitInfo visit;
	visit.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	visit.reward.spells.push_back(spell);
	shrine.configuration.info.push_back(visit);
	NK2AI::RewardEvaluator reward(gateway->nullkiller.get());
	EXPECT_EQ(reward.getGoldReward(&shrine, gelare), 250 * gelare->getSpellLevel(spell.toSpell()));
	EXPECT_EQ(reward.getGoldReward(&shrine, other), 0);
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, shrine, GameConstants::PLAYER_RESOURCES_CAP), 0);
	gelare->addSpellToSpellbook(spell);
	EXPECT_EQ(reward.getGoldReward(&shrine, gelare), 0);
}

TEST_F(WiseBenefactorAI, RewardSelectionCountsOnlyTheActualDistinctTeachingOutcome)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	CRewardableObject shrine(gameState().get());
	shrine.ID = Obj::SHRINE_OF_MAGIC_INCANTATION;
	shrine.tempOwner = PlayerColor::NEUTRAL;
	for(int index = 0; index < 4; ++index)
	{
		Rewardable::VisitInfo visit;
		visit.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
		if(index != 0)
			visit.reward.spells = {spell, spell, SpellID::NONE, SpellID(std::numeric_limits<int32_t>::max())};
		if(index == 3)
			visit.limiter.heroLevel = 2;
		shrine.configuration.info.push_back(visit);
	}
	const int award = 250 * gelare->getSpellLevel(spell.toSpell());
	for(const auto [mode, expected] : std::vector<std::pair<Rewardable::ESelectMode, int>>{
		{Rewardable::SELECT_FIRST, 0}, {Rewardable::SELECT_PLAYER, award},
		{Rewardable::SELECT_RANDOM, 2 * award / 3}, {Rewardable::SELECT_ALL, award}})
	{
		SCOPED_TRACE(static_cast<int>(mode));
		shrine.configuration.selectMode = mode;
		NK2AI::RewardEvaluator evaluator(gateway->nullkiller.get());
		EXPECT_EQ(evaluator.getGoldReward(&shrine, gelare), expected);
		EXPECT_EQ(evaluator.getGoldReward(&shrine, gelare), expected);
		EXPECT_EQ(evaluator.getGoldReward(&shrine, other), 0);
		EXPECT_FALSE(gelare->spellbookContainsSpell(spell));
	}
	gelare->addSpellToSpellbook(spell);
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, shrine, 0), 0);
	shrine.configuration.info.clear();
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, shrine, 0), 0);
}

TEST_F(WiseBenefactorAI, OrderedRewardsShareWalletHeadroomAndGrantOrdinaryGoldBeforeTeaching)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	SpellID second = SpellID::NONE;
	for(const auto & definition : LIBRARY->spellh->objects)
		if(definition && definition->getId() != spell && gelare->canLearnSpell(definition.get(), true)
			&& gelare->getSpellLevel(definition.get()) > 0)
		{
			second = definition->getId();
			break;
		}
	ASSERT_TRUE(second.hasValue());
	CRewardableObject shrine(gameState().get());
	shrine.ID = Obj::SHRINE_OF_MAGIC_INCANTATION;
	shrine.configuration.selectMode = Rewardable::SELECT_ALL;
	for(const auto taught : {spell, second})
	{
		Rewardable::VisitInfo visit;
		visit.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
		visit.reward.spells = {taught};
		shrine.configuration.info.push_back(visit);
	}
	const auto cap = GameConstants::PLAYER_RESOURCES_CAP;
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, shrine, cap - 100), 100);
	shrine.configuration.info.front().reward.resources[EGameResID::GOLD] = 100;
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, shrine, cap - 100), 0);
	shrine.configuration.info.front().reward.resources[EGameResID::GOLD] = 0;
	// Both spells are learned even if the first consumes all available headroom.
	// A later resource cost frees space for a genuinely new spell only.
	shrine.configuration.info[1].reward.spells = {spell};
	shrine.configuration.info[1].reward.resources[EGameResID::GOLD] = -100;
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, shrine, cap - 100), 100);
	shrine.configuration.info[1].reward.spells = {second};
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, shrine, cap - 100), 200);
	EXPECT_FALSE(gelare->spellbookContainsSpell(spell));
	EXPECT_FALSE(gelare->spellbookContainsSpell(second));
}
