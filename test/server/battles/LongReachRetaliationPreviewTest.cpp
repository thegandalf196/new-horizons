/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleMeleeApproachQueries.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/PossiblePlayerBattleAction.h"
#include "../../../lib/callback/GameRandomizer.h"

namespace
{
class LongReachRetaliationPreviewTest : public CastleSpecialtyTest
{
protected:
	void grant(CStack & stack, BonusType type, int value)
	{
		stack.addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type,
			BonusSource::CREATURE_ABILITY, value, BonusSourceID(stack.creatureId())));
	}
};
}




TEST_F(LongReachRetaliationPreviewTest, LongWeaponUsesProjectedDefenderForAdjacentRetaliation)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ivor", 1, false));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * actor = place(BattleSide::ATTACKER, "core:peasant", BattleHex(4, 5), 10, 1000);
	auto * victim = place(BattleSide::DEFENDER, "core:peasant", BattleHex(6, 5), 1000, 100);
	ASSERT_TRUE(actor && victim);
	grant(*actor, BonusType::LONG_WEAPON, 1);
	ASSERT_TRUE(battle()->isLongWeaponAttack(actor, victim));
	DamageEstimation remote;
	battle()->battleEstimateDamage(BattleAttackInfo(actor, victim, 0, false), &remote);
	EXPECT_EQ(remote.damage.max, 0);
	BattleAttackInfo adjacent(actor, victim, 0, false);
	adjacent.defenderPos = BattleHex(5, 5);
	EXPECT_FALSE(battleMeleeApproach::isLongWeaponAttack(*battle(), actor, victim, adjacent.attackerPos, adjacent.defenderPos));
	DamageEstimation counter;
	battle()->battleEstimateDamage(adjacent, &counter);
	EXPECT_GT(counter.damage.max, 0);
	EXPECT_EQ(actor->getPosition(), BattleHex(4, 5));
	EXPECT_EQ(victim->getPosition(), BattleHex(6, 5));
	// Returning to the live descriptor must still use the original remote target.
	DamageEstimation repeated;
	battle()->battleEstimateDamage(BattleAttackInfo(actor, victim, 0, false), &repeated);
	EXPECT_EQ(repeated.damage.max, 0);
}

TEST_F(LongReachRetaliationPreviewTest, ProjectedLongWeaponTargetDoesNotEraseAnotherUnitsBlocker)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ivor", 1, false));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * actor = place(BattleSide::ATTACKER, "core:peasant", BattleHex(4, 5), 10, 1000);
	auto * victim = place(BattleSide::DEFENDER, "core:peasant", BattleHex(8, 5), 1000, 100);
	auto * blocker = place(BattleSide::DEFENDER, "core:peasant", BattleHex(5, 5), 1000, 100);
	ASSERT_TRUE(actor && victim && blocker);
	grant(*actor, BonusType::LONG_WEAPON, 1);
	auto queriedVictim = victim->acquireState();
	queriedVictim->setPosition(blocker->getPosition());
	EXPECT_FALSE(battleMeleeApproach::isLongWeaponAttack(*battle(), actor, queriedVictim.get(), actor->getPosition(), BattleHex(6, 5)));
	EXPECT_EQ(battle()->battleGetUnitByPos(blocker->getPosition(), true)->unitId(), blocker->unitId());
	EXPECT_EQ(blocker->getPosition(), BattleHex(5, 5));
}

TEST_F(LongReachRetaliationPreviewTest, PlayerForecastIncludesEnemyLeadershipEfficiencyInRetaliation)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ivor", 1, false));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * actor = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 5), 20, 1000);
	auto * victim = place(BattleSide::DEFENDER, "core:stoneGolem", BattleHex(7, 5), 300, 100);
	ASSERT_TRUE(actor && victim);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(actor));
	const double efficiency = battle()->battleLeadershipReadout(victim).efficiency;
	ASSERT_LT(efficiency, 1.0);
	// The attacking player cannot inspect the enemy hero, but the enemy stack
	// really retaliates at this efficiency, so the forecast must use it.
	const auto player = std::make_shared<CPlayerBattleCallback>(battle(), attackerSideHero->getOwner());
	ASSERT_EQ(player->battleGetFightingHero(BattleSide::DEFENDER), nullptr);
	EXPECT_DOUBLE_EQ(player->battleLeadershipReadout(victim).efficiency, efficiency);
	DamageEstimation retaliation;
	BattleAttackInfo attack(actor, victim, 0, false);
	attack.attackerPos = actor->getPosition();
	player->battleEstimateDamage(attack, &retaliation);
	const auto previous = server.attacks.size();
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(actor, victim->getPosition(), actor->getPosition(), false)));
	const auto counter = std::find_if(server.attacks.begin() + static_cast<std::ptrdiff_t>(previous), server.attacks.end(),
		[&](const BattleAttack & packet) { return packet.counter() && packet.stackAttacking == victim->unitId(); });
	ASSERT_NE(counter, server.attacks.end());
	EXPECT_GE(counter->bsa.front().damageAmount, retaliation.damage.min);
	EXPECT_LE(counter->bsa.front().damageAmount, retaliation.damage.max);
}
