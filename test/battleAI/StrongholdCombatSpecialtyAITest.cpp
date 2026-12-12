/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#if ENABLE_BATTLE_AI
#include "../server/battles/CastleSpecialtyFixture.h"
#include "../../AI/BattleAI/AttackPossibility.h"
#include "../../AI/BattleAI/PhysicalStrikeProjection.h"
#include "../../lib/battle/NewHorizonsStrongholdCombatSpecialties.h"

namespace
{
class StrongholdCombatSpecialtyAITest : public CastleSpecialtyTest
{
protected:
	void board()
	{
		environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
		live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
		parent = std::make_shared<HypotheticBattle>(environment.get(), live);
	}
};
}

TEST_F(StrongholdCombatSpecialtyAITest, ProjectedCasualtiesMarkOnlyTheCausalKillerAndRestoreIntoSelectedBranch)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:dessa"));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * victim = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(7, 5), 200, 100);
	auto * ally = place(BattleSide::ATTACKER, "core:goblin", BattleHex(6, 6), 100, 300);
	auto * killer = place(BattleSide::DEFENDER, "core:angel", BattleHex(8, 5), 3, 1000);
	ASSERT_TRUE(victim && ally && killer);
	effect(killer, Bonus(BonusDuration::ONE_BATTLE, BonusType::BLOCKS_RETALIATION, BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(killer));
	double expected = 0;
	{
		board();
		sibling = std::make_shared<HypotheticBattle>(environment.get(), parent);
		{
			auto wounded = std::make_shared<HypotheticBattle>(environment.get(), parent);
			auto woundedVictim = wounded->getForUpdate(victim->unitId());
			PhysicalStrikeProjection strike(wounded.get());
			int64_t wound = 1;
			strike.damage(*wounded, BattleAttackInfo(wounded->battleGetUnitByID(killer->unitId()),
				woundedVictim.get(), 0, false), *woundedVictim, wound, battle::DamageProvenance::PHYSICAL_CREATURE);
			strike.finish(killer->unitId());
			EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(*wounded,
				BattleAttackInfo(wounded->battleGetUnitByID(ally->unitId()), wounded->battleGetUnitByID(killer->unitId()), 0, false)), 1.0);
		}
		DamageCache damage;
		const auto before = damage.getDamage(parent->battleGetUnitByID(ally->unitId()),
			parent->battleGetUnitByID(killer->unitId()), parent);
		const auto preview = AttackPossibility::evaluate(BattleAttackInfo(parent->battleGetUnitByID(killer->unitId()),
			parent->battleGetUnitByID(victim->unitId()), 0, false), killer->getPosition(), damage, parent);
		ASSERT_NE(preview.effectPreview, nullptr);
		const auto & forecast = *preview.effectPreview;
		const auto * forecastKiller = forecast.battleGetUnitByID(killer->unitId());
		EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(forecast,
			BattleAttackInfo(forecast.battleGetUnitByID(ally->unitId()), forecastKiller, 0, false)), 1.1);
		child = std::make_shared<HypotheticBattle>(environment.get(), parent);
		PhysicalStrikeProjection::restoreEffects(*child, forecast);
		EXPECT_GT(damage.getDamage(child->battleGetUnitByID(ally->unitId()), child->battleGetUnitByID(killer->unitId()), child), before);
		EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(*sibling,
			BattleAttackInfo(sibling->battleGetUnitByID(ally->unitId()), sibling->battleGetUnitByID(killer->unitId()), 0, false)), 1.0);
		EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(*battle(), BattleAttackInfo(ally, killer, 0, false)), 1.0);
		// Only compare stable numeric receipts after authority advances the source.
		expected = newHorizonsStrongholdCombat::vendettaMultiplier(forecast,
			BattleAttackInfo(forecast.battleGetUnitByID(ally->unitId()), forecastKiller, 0, false));
	}
	child.reset(); sibling.reset(); parent.reset();
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(killer, victim, killer->getPosition()), PlayerColor(1)));
	EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(*battle(), BattleAttackInfo(ally, killer, 0, false)), expected);
}

TEST_F(StrongholdCombatSpecialtyAITest, SavedStrongmanDamageUsesTheNativeForecastPipeline)
{
	restored["strongman"]["basePercent"].Integer() = 15;
	restored["strongman"]["percentOfBasePerLevel"].Integer() = 3;
	ASSERT_NO_FATAL_FAILURE(specialist("core:terek", 11));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:ancientBehemoth", BattleHex(4, 5), 4, 1000);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(5, 5), 1000, 100);
	ASSERT_TRUE(source && target);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	board();
	const auto actual = battle()->calculateDmgRange(BattleAttackInfo(source, target, 0, false)).damage;
	const auto expected = parent->calculateDmgRange(BattleAttackInfo(parent->battleGetUnitByID(source->unitId()),
		parent->battleGetUnitByID(target->unitId()), 0, false)).damage;
	EXPECT_EQ(actual.min, expected.min);
	EXPECT_EQ(actual.max, expected.max);
	EXPECT_GT(newHorizonsStrongholdCombat::strongmanMultiplier(*parent,
		BattleAttackInfo(parent->battleGetUnitByID(source->unitId()), parent->battleGetUnitByID(target->unitId()), 0, false)), 1.0);
}

TEST_F(StrongholdCombatSpecialtyAITest, BattleHungryOpeningDamageIsCapturedByOrdinaryForecast)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:cragHack", 20));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:bloodrage")),
		MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	// Roster cleanup is a destruction event; retain the genuine opening armies.
	ASSERT_NO_FATAL_FAILURE(startBattle());
	for(const auto & unit : battle()->stacks)
		if(unit->unitSlot() == SlotID(0))
			(unit->unitSide() == BattleSide::ATTACKER ? actor : enemy) = unit.get();
	ASSERT_TRUE(actor && enemy);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	board();
	ASSERT_EQ(battle()->getSide(BattleSide::ATTACKER).bloodrageDamagePercent, 15);
	EXPECT_EQ(parent->getBloodrageDamagePercent(BattleSide::ATTACKER), 15);
	const auto actual = battle()->calculateDmgRange(BattleAttackInfo(actor, enemy, 0, false)).damage;
	const auto expected = parent->calculateDmgRange(BattleAttackInfo(parent->battleGetUnitByID(actor->unitId()),
		parent->battleGetUnitByID(enemy->unitId()), 0, false)).damage;
	EXPECT_EQ(actual.min, expected.min);
	EXPECT_EQ(actual.max, expected.max);
}

#endif
