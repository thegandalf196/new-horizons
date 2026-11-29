/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#if ENABLE_BATTLE_AI
#include "../server/battles/CastleSpecialtyFixture.h"
#include "../../AI/BattleAI/AttackPossibility.h"
#include "../../AI/BattleAI/HeroActionSelection.h"
#include "../../lib/battle/NewHorizonsHydraKeeper.h"
#include "../../lib/spells/CSpell.h"
#include "../../server/battles/BattleFortressSpecialties.h"
namespace
{
class FortressSpecialtyAITest : public CastleSpecialtyTest
{
protected:
	void board()
	{
		environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
		callback = std::make_shared<heroQueueTest::QueueCallback>();
		callback->onBattleStarted(battle());
		live = callback->getBattle(BattleID(0));
		parent = std::make_shared<HypotheticBattle>(environment.get(), live);
	}
};
}
TEST_F(FortressSpecialtyAITest, HydraRoundForecastMatchesAuthoritativeRestorationAndKeepsSibling)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:merist", 20, false));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	active = place(BattleSide::ATTACKER, "core:hydra", BattleHex(3, 5), 10, 1000);
	enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(12, 5), 100, 100);
	ASSERT_TRUE(active && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(injure(active, active->getAvailableHealth() - 2 * active->getMaxHealth()));
	ASSERT_NO_FATAL_FAILURE(board());
	sibling = std::make_shared<HypotheticBattle>(environment.get(), parent);
	const auto before = active->getAvailableHealth();
	ASSERT_GT(newHorizonsHydraKeeper::healing(*battle(), *active), 0);
	parent->nextRound();
	EXPECT_GT(parent->battleGetUnitByID(active->unitId())->getAvailableHealth(), before);
	EXPECT_EQ(sibling->battleGetUnitByID(active->unitId())->getAvailableHealth(), before);
	EXPECT_EQ(active->getAvailableHealth(), before);
	BattleNextRound next;
	next.battleID = BattleID(0);
	gameHandler->sendAndApply(next);
	battleFortressSpecialties::healHydras(*gameHandler, *battle());
	EXPECT_EQ(parent->battleGetUnitByID(active->unitId())->getAvailableHealth(), active->getAvailableHealth());
	EXPECT_EQ(parent->battleGetUnitByID(active->unitId())->getCount(), active->getCount());
	EXPECT_LE(active->getCount(), 10);
}

TEST_F(FortressSpecialtyAITest, WitheringHexValuesItsAdjacentEnemyAlongsideThePrimary)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:mirlanda", 10, false));
	const SpellID frailty(SpellID::decode("new-horizons:frailty"));
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, frailty, "new-horizons:shadowMagic"));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	active = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(1, 5), 1, 1000);
	actor = place(BattleSide::ATTACKER, "core:marksman", BattleHex(3, 5), 40, 800);
	enemy = place(BattleSide::DEFENDER, "core:archangel", BattleHex(12, 5), 100, 100);
	auto * neighbor = place(BattleSide::DEFENDER, "core:archangel", BattleHex(14, 5), 100, 100);
	auto * isolated = place(BattleSide::DEFENDER, "core:archangel", BattleHex(12, 8), 100, 100);
	ASSERT_TRUE(active && actor && enemy && neighbor && isolated);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(active));
	ASSERT_NO_FATAL_FAILURE(board());
	struct Observer : heroActionSelection::Observer
	{
		std::map<size_t, heroActionSelection::CandidateValue> values;
		std::map<size_t, heroActionSelection::CandidateIdentity> identities;
		void candidate(heroActionSelection::CandidateValue value) noexcept override { values.insert_or_assign(value.ordinal, value); }
		void selected(heroActionSelection::SelectionValue) noexcept override {}
		bool observeIdentity() const noexcept override { return true; }
		void candidateIdentity(size_t ordinal, heroActionSelection::CandidateIdentity identity) noexcept override
		{ identities.insert_or_assign(ordinal, std::move(identity)); }
	} observer;
	DamageCache damage;
	damage.buildDamageCache(parent, BattleSide::ATTACKER);
	BattleEvaluator evaluator(environment, callback, parent, damage, active, PlayerColor(0), BattleID(0), BattleSide::ATTACKER, 1.0f, 2);
	evaluator.selectStackAction(active);
	evaluator.attemptCastingSpell(active, true, &observer);
	std::map<uint32_t, float> best;
	for(const auto & [ordinal, value] : observer.values)
	{
		if(value.spell != frailty || value.command != HeroCommand::NONE) continue;
		const auto & targets = observer.identities.at(ordinal).targets;
		if(targets.empty() || !targets.front().unitId) continue;
		const auto id = *targets.front().unitId;
		if(!best.contains(id) || value.value > best.at(id)) best[id] = value.value;
	}
	ASSERT_TRUE(best.contains(enemy->unitId()));
	ASSERT_TRUE(best.contains(isolated->unitId()));
	EXPECT_GT(best.at(enemy->unitId()), best.at(isolated->unitId()));
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, frailty, enemy)));
	EXPECT_TRUE(neighbor->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(frailty)));
	EXPECT_TRUE(enemy->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(frailty)));
	EXPECT_FALSE(isolated->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(frailty)));
	EXPECT_FALSE(actor->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(frailty)));
}
#endif
