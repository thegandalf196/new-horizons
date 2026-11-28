/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsDungeonCreatureSpecialties.h"
#include "../../../lib/battle/NewHorizonsCoordinatedMarks.h"
#include "../../../lib/battle/NewHorizonsParalyzingGaze.h"
#include "../../../lib/battle/NewHorizonsToxicSting.h"
#include "../../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
namespace
{
class DungeonCreatureSpecialtyTest : public CastleSpecialtyTest
{
protected:
	void applyPlan(const newHorizonsOrdinaryStrike::EffectPlan & plan)
	{
		SetStackEffect packet;
		packet.battleID = BattleID(0);
		if(!plan.remove.empty()) packet.toRemove.emplace_back(plan.target, plan.remove);
		if(!plan.add.empty()) packet.toAdd.emplace_back(plan.target, plan.add);
		gameHandler->sendAndApply(packet);
	}
};
}
TEST_F(DungeonCreatureSpecialtyTest, AjitBeholderLineFliesAndReachesWithoutAmmoOrRangedPenalty)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:ajit", 10));
	attackerSideHero->initHero(*gameHandler->randomizer);
	ASSERT_EQ(attackerSideHero->level, 10);
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * eye = place(BattleSide::ATTACKER, "core:evilEye", BattleHex(4, 5), 20, 1000);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 500, 100);
	ASSERT_TRUE(eye && target);
	EXPECT_TRUE(newHorizonsDungeonCreatures::mutatedBrood(*battle(), *eye));
	EXPECT_TRUE(eye->hasBonusOfType(BonusType::FLYING));
	EXPECT_EQ(eye->valOfBonuses(BonusType::LONG_REACH), 2);
	EXPECT_EQ(eye->shots.total(), 0);
	EXPECT_FALSE(eye->isShooter());
	EXPECT_FALSE(battle()->battleCanShoot(eye, target->getPosition()));
	EXPECT_TRUE(battle()->isMeleeAttackPossibleWithLongReach(eye, target));
	EXPECT_TRUE(newHorizonsParalyzingGaze::qualifiesAttack(*battle(), eye, target, false, true, false));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(eye));
	const auto health = target->getAvailableHealth();
	const auto attacks = server.attacks.size();
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(eye, target, eye->getPosition())));
	EXPECT_LT(target->getAvailableHealth(), health);
	EXPECT_TRUE(newHorizonsParalyzingGaze::pending(*target));
	EXPECT_EQ(eye->shots.available(), 0);
	ASSERT_EQ(server.attacks.size(), attacks + 1);
	EXPECT_FALSE(server.attacks.back().shot());
}
TEST_F(DungeonCreatureSpecialtyTest, HistoricalAjitKeepsRangedGaze)
{
	stripped = {"mutatedBrood"};
	ASSERT_NO_FATAL_FAILURE(specialist("core:ajit"));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * eye = place(BattleSide::ATTACKER, "core:evilEye", BattleHex(4, 5), 20, 1000);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 500, 100);
	ASSERT_TRUE(eye && target);
	EXPECT_FALSE(newHorizonsDungeonCreatures::mutatedBrood(*battle(), *eye));
	EXPECT_TRUE(eye->isShooter());
	EXPECT_GT(eye->shots.total(), 0);
	EXPECT_FALSE(newHorizonsParalyzingGaze::qualifiesAttack(*battle(), eye, target, false, true, false));
	EXPECT_TRUE(newHorizonsParalyzingGaze::qualifiesAttack(*battle(), eye, target, true, true, false));
}
TEST_F(DungeonCreatureSpecialtyTest, FeatheredFeintChargesFollowDifferentFriendlyPrimaryAttacks)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:lorelei", 10));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * harpy = place(BattleSide::ATTACKER, "core:harpy", BattleHex(7, 4), 20, 1000);
	auto * trog = place(BattleSide::ATTACKER, "core:troglodyte", BattleHex(6, 5), 100, 500);
	auto * victim = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 500, 100);
	ASSERT_TRUE(harpy && trog && victim);
	const auto forecast = [&](const BattleAttackInfo & attack)
	{
		DamageEstimation retaliation;
		battle()->battleEstimateDamage(attack, &retaliation);
		return retaliation.damage;
	};
	BattleAttackInfo same(harpy, victim, 0, false), other(trog, victim, 0, false);
	EXPECT_GT(forecast(other).max, 0);
	auto plan = newHorizonsCoordinatedMarks::completedReturn(*battle(), *harpy, *victim, true);
	ASSERT_EQ(plan.add.size(), 1u);
	EXPECT_EQ(plan.add.front().val, 2);
	applyPlan(plan);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), same));
	EXPECT_TRUE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), other));
	const auto marked = victim->getExportedBonusList().toJsonNode();
	const auto counters = victim->counterAttacks.available();
	EXPECT_EQ(forecast(other).min, 0);
	EXPECT_EQ(forecast(other).max, 0);
	EXPECT_GT(forecast(same).max, 0);
	EXPECT_EQ(victim->getExportedBonusList().toJsonNode(), marked);
	EXPECT_EQ(victim->counterAttacks.available(), counters);
	EXPECT_EQ(newHorizonsCoordinatedMarks::physicalProtectionIgnorePercent(*battle(), other), 0);
	plan.target = victim->unitId();
	plan.remove = newHorizonsCoordinatedMarks::consumed(*battle(), other);
	plan.add = newHorizonsCoordinatedMarks::remaining(*battle(), other);
	ASSERT_EQ(plan.add.size(), 1u);
	EXPECT_EQ(plan.add.front().val, 1);
	applyPlan(plan);
	EXPECT_TRUE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), other));
	EXPECT_EQ(forecast(other).max, 0);
	plan.remove = newHorizonsCoordinatedMarks::consumed(*battle(), other);
	plan.add = newHorizonsCoordinatedMarks::remaining(*battle(), other);
	EXPECT_TRUE(plan.add.empty());
	applyPlan(plan);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), other));
	EXPECT_GT(forecast(other).max, 0);
}
TEST_F(DungeonCreatureSpecialtyTest, ToxicStingHasAcceptedLevelScalingAndHistoricalFallback)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:synca", 1));
	EXPECT_EQ(newHorizonsDungeonCreatures::toxicStingChance(attackerSideHero), 20);
	attackerSideHero->level = 10;
	EXPECT_EQ(newHorizonsDungeonCreatures::toxicStingChance(attackerSideHero), 29);
	attackerSideHero->level = 21;
	EXPECT_EQ(newHorizonsDungeonCreatures::toxicStingChance(attackerSideHero), 40);
}

TEST_F(DungeonCreatureSpecialtyTest, AcceptedHarpyReturnMakesTheNextDifferentAllyAttackSafe)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:lorelei"));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * harpy = place(BattleSide::ATTACKER, "core:harpy", BattleHex(4, 5), 20, 1000);
	auto * trog = place(BattleSide::ATTACKER, "core:troglodyte", BattleHex(3, 6), 100, 900);
	auto * victim = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 500, 100);
	ASSERT_TRUE(harpy && trog && victim);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(harpy));
	const auto origin = harpy->getPosition();
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(harpy, victim, BattleHex(6, 5))));
	EXPECT_EQ(harpy->getPosition(), origin);
	const BattleAttackInfo own(harpy, victim, 0, false), ally(trog, victim, 0, false);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), own));
	ASSERT_TRUE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), ally));
	ASSERT_NO_FATAL_FAILURE(activate(trog));
	const auto before = trog->getAvailableHealth();
	const auto retaliations = victim->counterAttacks.available();
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(trog, victim, BattleHex(6, 5))));
	EXPECT_EQ(trog->getAvailableHealth(), before);
	EXPECT_EQ(victim->counterAttacks.available(), retaliations);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), ally));
}
TEST_F(DungeonCreatureSpecialtyTest, FeatheredFeintExpiresAtTheNextAuthoritativeRound)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:lorelei", 20));
	ASSERT_NO_FATAL_FAILURE(arena());
	// The ordinary fixture has four actors and a deterministic turn queue.
	auto * harpy = addStack(BattleSide::ATTACKER, creatureByName("core:harpy"), BattleHex(1, 8), 5);
	ASSERT_TRUE(harpy);
	const auto plan = newHorizonsCoordinatedMarks::completedReturn(*battle(), *harpy, *enemy, true);
	applyPlan(plan);
	const BattleAttackInfo allied(active, enemy, 0, false);
	ASSERT_TRUE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), allied));
	const auto round = battle()->battleGetRound();
	for(int actions = 0; actions < 10 && battle()->battleGetRound() == round; ++actions)
	{
		const auto * current = dynamic_cast<const CStack *>(battle()->battleActiveUnit());
		ASSERT_TRUE(current);
		ASSERT_TRUE(submit(BattleAction::makeDefend(current), current->unitOwner()));
	}
	ASSERT_EQ(battle()->battleGetRound(), round + 1);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), allied));
}

TEST_F(DungeonCreatureSpecialtyTest, FeatheredFeintPreviewKeepsUnmarkedCountersAndBraceDamage)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:lorelei", 10));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * harpy = place(BattleSide::ATTACKER, "core:harpy", BattleHex(7, 4), 20, 1000);
	auto * actor = place(BattleSide::ATTACKER, "core:troglodyte", BattleHex(6, 5), 100, 500);
	auto * marked = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 500, 100);
	auto * unmarked = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(5, 5), 500, 100);
	ASSERT_TRUE(harpy && actor && marked && unmarked);
	BattleAttackInfo brace(marked, actor, 0, false);
	brace.bracePreemptive = true;
	const auto beforeBrace = battle()->battleEstimateDamage(brace);
	const auto plan = newHorizonsCoordinatedMarks::completedReturn(*battle(), *harpy, *marked, true);
	ASSERT_EQ(plan.add.size(), 1u);
	applyPlan(plan);
	DamageEstimation counter;
	battle()->battleEstimateDamage(BattleAttackInfo(actor, unmarked, 0, false), &counter);
	EXPECT_GT(counter.damage.max, 0);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), brace));
	const auto afterBrace = battle()->battleEstimateDamage(brace);
	EXPECT_GT(afterBrace.damage.max, 0);
	EXPECT_EQ(afterBrace.damage.min, beforeBrace.damage.min);
	EXPECT_EQ(afterBrace.damage.max, beforeBrace.damage.max);

	auto expired = plan;
	expired.remove = expired.add;
	expired.add.front().turnsRemain = 0;
	applyPlan(expired);
	battle()->battleEstimateDamage(BattleAttackInfo(actor, marked, 0, false), &counter);
	EXPECT_GT(counter.damage.max, 0);
}

TEST_F(DungeonCreatureSpecialtyTest, HistoricalFeatheredFeintPreviewRetainsOrdinaryCounter)
{
	stripped = {"featheredFeint"};
	ASSERT_NO_FATAL_FAILURE(specialist("core:lorelei", 10));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * harpy = place(BattleSide::ATTACKER, "core:harpy", BattleHex(7, 4), 20, 1000);
	auto * actor = place(BattleSide::ATTACKER, "core:troglodyte", BattleHex(6, 5), 100, 500);
	auto * victim = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 500, 100);
	ASSERT_TRUE(harpy && actor && victim);
	applyPlan(newHorizonsCoordinatedMarks::completedReturn(*battle(), *harpy, *victim, true));
	const BattleAttackInfo attack(actor, victim, 0, false);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::deniesRetaliation(*battle(), attack));
	DamageEstimation counter;
	battle()->battleEstimateDamage(attack, &counter);
	EXPECT_GT(counter.damage.max, 0);
}
