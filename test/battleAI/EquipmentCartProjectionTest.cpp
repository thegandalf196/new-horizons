/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ProjectedTargetHitFixture.h"
#include "../../AI/BattleAI/HypotheticTentRiders.h"
#include "../../AI/BattleAI/PhysicalStrikeProjection.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/NewHorizonsBulwark.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"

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
TEST_F(EquipmentCartProjection, HellforgeUsesGogShotIgnitionAndLeavesLiveWorldUntouched)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:hellforge"));
	auto * gog = addStack(BattleSide::ATTACKER, creatureByName("core:gog"), BattleHex(95), 10);
	ASSERT_NE(gog, nullptr);
	resetChild();
	const auto before = child->battleGetUnitByID(incoming->unitId())->getAvailableHealth();
	const auto liveBefore = incoming->getAvailableHealth();
	const auto rawIgnition = newHorizonsCartEffects::fraction(100, newHorizonsCartEffects::hellforgeBasisPoints(60));
	const auto expectedEv = newHorizonsCartEffects::hellforgeDamage(*child,
		*child->battleGetUnitByID(incoming->unitId()), rawIgnition) / 2;
	auto actor = child->getForUpdate(gog->unitId());
	auto target = child->getForUpdate(incoming->unitId());
	BattleAttackInfo attack(actor.get(), target.get(), 0, true);
	PhysicalStrikeProjection projection(child.get());
	int64_t damage = 100;
	projection.damage(*child, attack, *target, damage, battle::DamageProvenance::PHYSICAL_CREATURE);
	projection.finish(actor->unitId());
	const auto * projectedTarget = child->battleGetUnitByID(incoming->unitId());
	EXPECT_EQ(projectedTarget->getAvailableHealth(), before - 100 - expectedEv);
	EXPECT_EQ(projectedTarget->burningIgnitionHex(), incoming->getPosition());
	EXPECT_EQ(incoming->getAvailableHealth(), liveBefore);
	EXPECT_FALSE(incoming->burningIgnitionHex().isValid());
}
TEST_F(EquipmentCartProjection, HellforgeExcludesNonGogAndMeleeAttacks)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:hellforge"));
	const auto before = child->battleGetUnitByID(incoming->unitId())->getAvailableHealth();
	strike(100, false, 0);
	strike(100, true, 0);
	EXPECT_EQ(child->battleGetUnitByID(incoming->unitId())->getAvailableHealth(), before - 200);
	EXPECT_FALSE(child->battleGetUnitByID(incoming->unitId())->burningIgnitionHex().isValid());
}
TEST_F(EquipmentCartProjection, VenomCapturesTwoFlatTicksForLizardmenOnlyAndDoesNotAffectLiveState)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:venomCauldron"));
	strike(100, true);
	EXPECT_FALSE(child->getForUpdate(incoming->unitId())->equipmentPoison);

	auto * lizard = addStack(BattleSide::ATTACKER, creatureByName("core:lizardman"), BattleHex(95), 10);
	ASSERT_NE(lizard, nullptr);
	resetChild();
	auto actor = child->getForUpdate(lizard->unitId());
	auto target = child->getForUpdate(incoming->unitId());
	BattleAttackInfo attack(actor.get(), target.get(), 0, true);
	PhysicalStrikeProjection projection(child.get());
	int64_t damage = 100;
	projection.damage(*child, attack, *target, damage, battle::DamageProvenance::PHYSICAL_CREATURE);
	projection.finish(actor->unitId());
	const auto afterTarget = child->getForUpdate(incoming->unitId());
	EXPECT_TRUE(afterTarget->equipmentPoison);
	EXPECT_EQ(afterTarget->physicalPoisonActivationsRemaining, 2);
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(afterTarget.get()), 8);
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
TEST_F(EquipmentCartProjection, TonicArmsOnlyForANormalActivationAndEndsWithIt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto actor = child->getForUpdate(braced->unitId());
	actor->tentRiders.tonicBasisPoints = 5000;
	actor->tentRiders.tonicCapHP = 200;
	tentRidersAI::begin(*actor, BattleUnitTurnReason::REDUCED_EXTRA_ACTIVATION);
	EXPECT_FALSE(actor->tentRiders.tonicArmed);
	EXPECT_FALSE(actor->tentRiders.empty());
	tentRidersAI::begin(*actor, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_TRUE(actor->tentRiders.tonicArmed);
	actor->tentRiders.completeNormal(true);
	EXPECT_TRUE(actor->tentRiders.tonicArmed);
	actor->tentRiders.completeNormal(false);
	EXPECT_TRUE(actor->tentRiders.empty());
}

TEST_F(EquipmentCartProjection, TonicRestoresItsShareOfAMeleeStrikeAndIsSpent)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto actor = child->getForUpdate(braced->unitId());
	int64_t injury = 120;
	actor->damage(injury);
	actor->tentRiders.tonicBasisPoints = 5000;
	actor->tentRiders.tonicCapHP = 40;
	actor->tentRiders.tonicArmed = true;
	const auto before = actor->getAvailableHealth();
	strike(60, true);
	EXPECT_EQ(child->battleGetUnitByID(braced->unitId())->getAvailableHealth(), before) << "A shot does not spend the tonic";
	strike(60);
	EXPECT_EQ(child->battleGetUnitByID(braced->unitId())->getAvailableHealth(), before + 30);
	EXPECT_TRUE(newHorizonsEquipment::tentRiders(*child->battleGetUnitByID(braced->unitId())).empty());
	strike(200);
	EXPECT_EQ(child->battleGetUnitByID(braced->unitId())->getAvailableHealth(), before + 30) << "Spent";
}

}
