/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#if ENABLE_BATTLE_AI
#include "../server/battles/CastleSpecialtyFixture.h"
#include "../../AI/BattleAI/AttackPossibility.h"
#include "../../AI/BattleAI/BattleExchangeVariant.h"
#include "../../AI/BattleAI/StormHeraldProjection.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/NewHorizonsConfluxCombatSpecialties.h"
#include "../../lib/battle/NewHorizonsFocusMagic.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/serializer/CMemorySerializer.h"
namespace
{
class ConfluxSpecialtyAITest : public CastleSpecialtyTest
{
protected:
	std::vector<CStack *> victims;
	CStack * friendNear = nullptr;
	void prepare(bool focus)
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:aenain", 20, false));
		attackerSideHero->initHero(*gameHandler->randomizer);
		ASSERT_EQ(attackerSideHero->level, 20);
		ASSERT_NO_FATAL_FAILURE(emptyField());
		active = place(BattleSide::ATTACKER, "core:airElemental", BattleHex(3, 5), 10, 1000);
		for(int column = 11; column <= 14; ++column)
			victims.push_back(place(BattleSide::DEFENDER, "core:pikeman", BattleHex(column, 5), 500, 100 - column));
		friendNear = place(BattleSide::ATTACKER, "core:pixie", BattleHex(11, 4), 100, 60);
		ASSERT_TRUE(active && friendNear);
		for(auto * victim : victims) ASSERT_NE(victim, nullptr);
		effect(victims[2], Bonus(BonusDuration::ONE_BATTLE, BonusType::PHYSICAL_DEFENSE,
			BonusSource::OTHER, 100, BonusSourceID()));
		forceMaximumDamage(active);
		effect(active, Bonus(BonusDuration::ONE_BATTLE, BonusType::NO_DISTANCE_PENALTY, BonusSource::OTHER, 1, BonusSourceID()));
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(active));
		if(focus)
		{
			const SpellID spell(SpellID::decode(newHorizonsFocusMagic::SPELL));
			for(auto bonus : newHorizonsFocusMagic::enchantment(*active, spell))
			{
				if(newHorizonsFocusMagic::isChargeMarker(bonus)) bonus.val = 1;
				effect(active, bonus);
			}
		}
		environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
		live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
		parent = std::make_shared<HypotheticBattle>(environment.get(), live);
		sibling = std::make_shared<HypotheticBattle>(environment.get(), parent);
	}
	void compare(bool focus)
	{
		ASSERT_NO_FATAL_FAILURE(prepare(focus));
		const auto ammo = active->shots.available();
		const auto source = active->acquireState()->save();
		const auto friendHealth = friendNear->getAvailableHealth();
		const auto rng = heroQueueTest::wire(*gameHandler->randomizer);
		const auto * actor = parent->battleGetUnitByID(active->unitId());
		const auto * primary = parent->battleGetUnitByID(victims.front()->unitId());
		const BattleAttackInfo attack(actor, primary, 0, true);
		const auto plan = stormHeraldAI::prepare(*parent, attack);
		ASSERT_TRUE(plan.active);
		ASSERT_EQ(plan.jumps.size(), 3u);
		for(size_t index = 0; index < plan.jumps.size(); ++index)
			EXPECT_EQ(plan.jumps[index].target, victims[index + 1]->unitId());
		if(!focus) EXPECT_GT(plan.jumps[0].damage, plan.jumps[1].damage);
		DamageCache cache;
		const auto preview = AttackPossibility::evaluate(attack, BattleHex::INVALID, cache, parent);
		const auto primaryValue = AttackPossibility::calculateDamageReduce(actor, primary,
			std::min<int64_t>(plan.primaryDamage, primary->getAvailableHealth()), cache, parent);
		EXPECT_GT(preview.defenderDamageReduce, primaryValue);
		ASSERT_NE(preview.effectPreview, nullptr);
		ASSERT_EQ(preview.fortuneStrikes.size(), 1u);
		EXPECT_EQ(preview.fortuneStrikes.front().hits.size(), 4u);
		EXPECT_EQ(preview.attackerState->shots.available(), ammo - 1);
		EXPECT_EQ(active->acquireState()->save(), source);
		EXPECT_EQ(heroQueueTest::wire(*gameHandler->randomizer), rng);
		auto replay = std::make_shared<HypotheticBattle>(environment.get(), parent);
		DamageCache replayCache;
		BattleExchangeVariant exchange;
		exchange.trackAttack(preview, replay, replayCache);
		EXPECT_EQ(replay->battleGetUnitByID(active->unitId())->acquireState()->shots.available(), ammo - 1);
		std::map<uint32_t, int64_t> expectedHealth;
		for(auto * victim : victims)
		{
			const auto expected = preview.effectPreview->battleGetUnitByID(victim->unitId())->getAvailableHealth();
			expectedHealth.emplace(victim->unitId(), expected);
			EXPECT_EQ(replay->battleGetUnitByID(victim->unitId())->getAvailableHealth(), expected);
			EXPECT_EQ(sibling->battleGetUnitByID(victim->unitId())->getAvailableHealth(), int64_t{500} * victim->getMaxHealth());
		}
		EXPECT_EQ(preview.effectPreview->battleGetUnitByID(friendNear->unitId())->getAvailableHealth(), friendHealth);
		server.attacks.clear();
		ASSERT_TRUE(submit(BattleAction::makeShotAttack(active, victims.front())));
		EXPECT_EQ(active->shots.available(), ammo - 1);
		EXPECT_EQ(std::ranges::count_if(server.attacks, [&](const auto & shot)
			{ return shot.stackAttacking == active->unitId() && shot.shot() && !shot.counter(); }), 4);
		for(auto * victim : victims)
		{
			EXPECT_EQ(expectedHealth.at(victim->unitId()), victim->getAvailableHealth());
		}
		EXPECT_EQ(friendNear->getAvailableHealth(), friendHealth);
		if(focus) EXPECT_EQ(newHorizonsFocusMagic::charges(*active), 0);
	}
};
}
TEST_F(ConfluxSpecialtyAITest, StormHeraldForecastAndSelectedReplayMatchOneNativeShot)
{
	ASSERT_NO_FATAL_FAILURE(compare(false));
}
TEST_F(ConfluxSpecialtyAITest, StormHeraldFreezesFocusOutputAndConsumesOneChargeAcrossItsJumps)
{
	ASSERT_NO_FATAL_FAILURE(compare(true));
}
#endif
