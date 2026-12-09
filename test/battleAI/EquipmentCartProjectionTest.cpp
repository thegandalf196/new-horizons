/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ProjectedTargetHitFixture.h"
#include "../../AI/BattleAI/HypotheticTentRiders.h"
#include "../../AI/BattleAI/PhysicalStrikeProjection.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/NewHorizonsBulwark.h"
#include "../../lib/battle/CUnitState.h"

namespace
{
class EquipmentCartProjection : public ProjectedTargetHitFixture
{
protected:
	void prepareCart(const char * artifact)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		attackerSideHero->setSecSkillLevel(
			SecondarySkill(SecondarySkill::decode("new-horizons:warMachines")),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		// Cart benefits scale with Supply: Expert Quartermaster gives 60.
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), ArtifactPosition::MACH2);
		while(battle()->getRound() < 1)
		{
			BattleNextRound next;
			next.battleID = BattleID(0);
			gameHandler->sendAndApply(next);
		}
		resetChild();
	}
	void strike(int64_t amount, bool shooting = false, int index = 0, bool retaliation = false)
	{
		auto actor = child->getForUpdate(braced->unitId());
		auto target = child->getForUpdate(incoming->unitId());
		BattleAttackInfo attack(actor.get(), target.get(), 0, shooting);
		attack.equipmentAttackIndex = index;
		attack.retaliation = retaliation;
		PhysicalStrikeProjection projection(child.get());
		projection.damage(*child, attack, *target, amount, battle::DamageProvenance::PHYSICAL_CREATURE);
		projection.finish(actor->unitId());
	}
};
TEST_F(EquipmentCartProjection, HellforgeUsesActualBodyLossAndLeavesLiveWorldUntouched)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:hellforge"));
	const auto before = child->battleGetUnitByID(incoming->unitId())->getAvailableHealth();
	const auto liveBefore = incoming->getAvailableHealth();
	const auto bonus = newHorizonsCartEffects::hellforgeDamage(*child,
		*child->battleGetUnitByID(incoming->unitId()), 16);
	strike(100);
	EXPECT_EQ(child->battleGetUnitByID(incoming->unitId())->getAvailableHealth(), before - 100 - bonus);
	EXPECT_EQ(incoming->getAvailableHealth(), liveBefore);
}
TEST_F(EquipmentCartProjection, HellforgeExcludesLaterStrikeAndRetaliation)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:hellforge"));
	const auto before = child->battleGetUnitByID(incoming->unitId())->getAvailableHealth();
	strike(100, false, 1);
	strike(100, false, 0, true);
	EXPECT_EQ(child->battleGetUnitByID(incoming->unitId())->getAvailableHealth(), before - 200);
}
TEST_F(EquipmentCartProjection, VenomCapturesTwoFlatTicksAndDoesNotAffectLiveState)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:venomCauldron"));
	strike(100, true);
	const auto target = child->getForUpdate(incoming->unitId());
	EXPECT_TRUE(target->equipmentPoison);
	EXPECT_EQ(target->physicalPoisonActivationsRemaining, 2);
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(target.get()), 8);
	EXPECT_FALSE(incoming->equipmentPoison);
}
TEST_F(EquipmentCartProjection, CapacitorShredIsProjectedOnTheBranchOnly)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:arcaneCapacitor"));
	auto * mage = addStack(BattleSide::ATTACKER, creatureByName("core:mage"), BattleHex(95), 10);
	ASSERT_NE(mage, nullptr);
	resetChild();
	auto actor = child->getForUpdate(mage->unitId());
	auto target = child->getForUpdate(incoming->unitId());
	BattleAttackInfo attack(actor.get(), target.get(), 0, true);
	PhysicalStrikeProjection projection(child.get());
	int64_t damage = 100;
	projection.damage(*child, attack, *target, damage, battle::DamageProvenance::PHYSICAL_CREATURE);
	projection.finish(actor->unitId());
	EXPECT_EQ(child->battleGetUnitByID(incoming->unitId())->magicalProtectionShredBasisPoints(), 1100);
	EXPECT_EQ(incoming->magicalProtectionShredBasisPoints(), 0);
}
TEST_F(EquipmentCartProjection, ReliquarySoulsAreProjectedOnTheBranchOnly)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:soulReliquary"));
	const auto perCreature = incoming->getMaxHealth();
	strike(int64_t{perCreature} * 10);
	EXPECT_EQ(child->getCartEffectState(BattleSide::ATTACKER).reliquarySouls, 10);
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).reliquarySouls, 0);
}
TEST_F(EquipmentCartProjection, GroveHealsOnlySurvivingWoundsAndResumedWaitDoesNotTickAgain)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto target = child->getForUpdate(braced->unitId());
	int64_t injury = target->getMaxHealth() + 15;
	target->damage(injury);
	const auto remaining = target->getCount();
	target->tentRiders.grovePendingHP = 100;
	tentRidersAI::begin(*target, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_EQ(target->getCount(), remaining);
	EXPECT_EQ(target->getFirstHPleft(), target->getMaxHealth());
	EXPECT_EQ(target->tentRiders.grovePendingHP, 0);
	int64_t secondWound = 10;
	target->damage(secondWound);
	target->waiting = true;
	target->tentRiders.grovePendingHP = 30;
	tentRidersAI::begin(*target, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_EQ(target->getSurvivingMissingHealth(), 10);
	EXPECT_EQ(target->tentRiders.grovePendingHP, 30);
}
TEST_F(EquipmentCartProjection, ExtraActivationPreservesPreparationAndCompletedNormalSlotExpiresIt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto actor = child->getForUpdate(braced->unitId());
	actor->tentRiders.apothecaryBasisPoints = 2200;
	actor->tentRiders.yurtBasisPoints = 1700;
	tentRidersAI::begin(*actor, BattleUnitTurnReason::REDUCED_EXTRA_ACTIVATION);
	EXPECT_FALSE(actor->tentRiders.normalActivation);
	EXPECT_EQ(actor->tentRiders.apothecaryBasisPoints, 2200);
	tentRidersAI::begin(*actor, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_TRUE(actor->tentRiders.normalActivation);
	actor->tentRiders.completeNormal(true);
	EXPECT_EQ(actor->tentRiders.yurtBasisPoints, 1700);
	actor->tentRiders.completeNormal(false);
	EXPECT_EQ(actor->tentRiders.apothecaryBasisPoints, 0);
	EXPECT_EQ(actor->tentRiders.yurtBasisPoints, 0);
}

TEST_F(EquipmentCartProjection, PainReturnsFromLethalBodyLossAndSpendsItsSingleHit)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto target = child->getForUpdate(incoming->unitId());
	auto actor = child->getForUpdate(braced->unitId());
	target->tentRiders.painReturnBasisPoints = 1900;
	const auto before = actor->getAvailableHealth();
	const auto body = target->getAvailableHealth();
	strike(body);
	EXPECT_FALSE(target->alive());
	EXPECT_EQ(actor->getAvailableHealth(), before - body * 19 / 100);
	EXPECT_EQ(target->tentRiders.painReturnBasisPoints, 0);
}
TEST_F(EquipmentCartProjection, PainPreservesItsHitWhenOnlyTemporaryHealthIsLost)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto target = child->getForUpdate(incoming->unitId());
	auto actor = child->getForUpdate(braced->unitId());
	target->tentRiders.painReturnBasisPoints = 1900;
	target->editHealth()->setTemporaryHitPoints(50);
	const auto before = actor->getAvailableHealth();
	strike(40);
	EXPECT_EQ(actor->getAvailableHealth(), before);
	EXPECT_EQ(target->tentRiders.painReturnBasisPoints, 1900);
	strike(110);
	EXPECT_EQ(actor->getAvailableHealth(), before - 19);
	EXPECT_EQ(target->tentRiders.painReturnBasisPoints, 0);
}

}
