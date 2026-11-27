/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "nullkiller2/NullkillerTest.h"
#include "AI/Nullkiller2/Engine/ConfluxAdventureRewards.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "AI/Nullkiller2/Engine/PriorityEvaluator.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CRewardableObject.h"
#include "lib/spells/CSpell.h"

class WiseBenefactorAI : public NullkillerTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		NullkillerTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
};

TEST_F(WiseBenefactorAI, ShrineGoldRequiresAnEligibleNewSpellAndOnlyBenefitsGelare)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:gelare")), PlayerColor(0))
		.hero({24, 24, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0));
	startWithMap(std::move(builder));
	auto * gelare = findHeroAt({5, 5, 0});
	auto * other = findHeroAt({24, 24, 0});
	ASSERT_TRUE(gelare && other);
	const auto havoc = SecondarySkill(SecondarySkill::decode("new-horizons:havocMagic"));
	const SpellID spell(SpellID::FIREBALL);
	gelare->removeSpellFromSpellbook(spell);
	gelare->level = 1;
	gelare->setSecSkillLevel(havoc, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(gelare->canLearnSpell(spell.toSpell(), true));
	CRewardableObject shrine(gameState().get());
	shrine.ID = Obj::SHRINE_OF_MAGIC_INCANTATION;
	shrine.tempOwner = PlayerColor::NEUTRAL;
	Rewardable::VisitInfo visit;
	visit.visitType = Rewardable::EEventType::EVENT_FIRST_VISIT;
	visit.reward.spells.push_back(spell);
	shrine.configuration.info.push_back(visit);
	revealMap(PlayerColor(0));
	auto gateway = makeGateway(PlayerColor(0));
	NK2AI::RewardEvaluator reward(gateway->nullkiller.get());
	EXPECT_EQ(reward.getGoldReward(&shrine, gelare), 250 * gelare->getSpellLevel(spell.toSpell()));
	EXPECT_EQ(reward.getGoldReward(&shrine, other), 0);
	EXPECT_EQ(NK2AI::wiseBenefactorTeachingReward(gelare, visit.reward, GameConstants::PLAYER_RESOURCES_CAP), 0);
	gelare->addSpellToSpellbook(spell);
	EXPECT_EQ(reward.getGoldReward(&shrine, gelare), 0);
}
