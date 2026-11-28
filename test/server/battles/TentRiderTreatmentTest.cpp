/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/NewHorizonsTentRiders.h"
#include "../../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../../lib/battle/FirstAidTreatment.h"
#include "../../../lib/battle/UnitShieldState.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/NewHorizonsMetamagicCore.h"
#include "../../../server/battles/BattleTentRiders.h"
#include <array>

namespace
{
class TentRiderTreatmentTest : public HeroCommandFixture
{
protected:
	CStack * tent = nullptr;
	CStack * patient = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}

	void prepare(const char * item)
	{
		startGame();
		const SecondarySkill machines(SecondarySkill::decode("new-horizons:warMachines"));
		attackerSideHero->setSecSkillLevel(machines, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(item)), ArtifactPosition::MACH3);
		attackerSideHero->clearSlots();
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:behemoth"), 10));
		startBattle();
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == BattleSide::ATTACKER)
			{
				if(stack->isFirstAidTent()) tent = stack.get();
				if(stack->creatureId() == creatureByName("core:behemoth")) patient = stack.get();
			}
		ASSERT_NE(tent, nullptr);
		ASSERT_NE(patient, nullptr);
		beginCombat();
		// Preserve an opponent's pending input after the Tent action so assertions
		// observe the freshly treated recipient before its next normal slot.
		auto state = patient->acquireState();
		state->movedThisRound = true;
		publish(*state);
	}

	void publish(battle::CUnitState & state, int64_t health = 0)
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		UnitChanges update(state.unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state.save();
		update.healthDelta = health;
		pack.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(pack);
	}

	bool treat()
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = tent->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
		BattleAction action;
		action.side = BattleSide::ATTACKER;
		action.actionType = EActionType::STACK_HEAL;
		action.stackNumber = tent->unitId();
		action.aimToUnit(patient);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}
};

TEST_F(TentRiderTreatmentTest, HealthyWardPatientIsLegalAndAbsorbsOnlyHostileSpellDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:arcaneWardTent"));
	ASSERT_TRUE(battle()->battleGetFirstAidHealingPreview(tent, patient).usefulRider);
	ASSERT_TRUE(treat());
	ASSERT_EQ(patient->tentRiders.wardRemainingHP, 68);
	const auto before = patient->getAvailableHealth();
	auto hostile = patient->acquireState();
	int64_t damage = 100;
	battle::DamageContext context{battle::DamageClass::MAGICAL, battle::DamageOrigin::HERO_SPELL};
	context.hostileSpell = true;
	hostile->damageWithContext(damage, false, battle::DamageProvenance::SPELL, context);
	EXPECT_EQ(before - hostile->getAvailableHealth(), 32);
	EXPECT_EQ(hostile->tentRiders.wardRemainingHP, 0);
	auto allied = patient->acquireState();
	damage = 100;
	context.hostileSpell = false;
	allied->damageWithContext(damage, false, battle::DamageProvenance::SPELL, context);
	EXPECT_EQ(before - allied->getAvailableHealth(), 100);
	EXPECT_EQ(allied->tentRiders.wardRemainingHP, 68);
}

TEST_F(TentRiderTreatmentTest, HealthyYurtPatientReceivesOnePreparedOutgoingBenefit)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:shamansYurt"));
	ASSERT_TRUE(battle()->battleCanHealWithFirstAidTent(tent, patient));
	ASSERT_TRUE(treat());
	EXPECT_EQ(patient->tentRiders.yurtBasisPoints, 1700);
	EXPECT_FALSE(patient->tentRiders.outgoingArmed);
	newHorizonsEquipment::beginTentRecipientActivation(*gameHandler, *battle(), *patient, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_TRUE(patient->tentRiders.outgoingArmed);
	EXPECT_TRUE(patient->tentRiders.normalActivation);
	newHorizonsEquipment::completeTentRecipientActivation(*gameHandler, *battle(), *patient, true);
	EXPECT_EQ(patient->tentRiders.yurtBasisPoints, 1700);
	newHorizonsEquipment::completeTentRecipientActivation(*gameHandler, *battle(), *patient, false);
	EXPECT_EQ(patient->tentRiders.yurtBasisPoints, 0);
}

TEST_F(TentRiderTreatmentTest, HealthyHutPatientGetsEquipmentProtectionOutsideSpellDispel)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:witchDoctorsHut"));
	ASSERT_TRUE(treat());
	EXPECT_EQ(patient->tentRiders.hutReductionBasisPoints, 1520);
	const auto reduction = patient->getBonuses(CSelector([](const Bonus * bonus)
	{
		return newHorizonsEquipment::isTentRiderBonus(bonus)
			&& bonus->type == BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS;
	}));
	ASSERT_EQ(reduction->size(), 1u);
	EXPECT_EQ(reduction->front()->val, 1520);
	EXPECT_EQ(reduction->front()->source, BonusSource::OTHER);
	newHorizonsEquipment::beginTentRecipientActivation(*gameHandler, *battle(), *patient, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_EQ(patient->tentRiders.hutReductionBasisPoints, 0);
	EXPECT_FALSE(patient->hasBonus(CSelector([](const Bonus * bonus)
	{
		return newHorizonsEquipment::isTentRiderBonus(bonus)
			&& bonus->type == BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS;
	})));
}

TEST_F(TentRiderTreatmentTest, HealthySanctuaryPatientGetsResistanceUntilNormalSlot)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:elementalSanctuary"));
	const auto before = battle()->battleGetMagicResistance(patient);
	ASSERT_TRUE(treat());
	EXPECT_EQ(patient->tentRiders.sanctuaryBasisPoints, 2200);
	EXPECT_GE(battle()->battleGetMagicResistance(patient), before);
	EXPECT_LE(battle()->battleGetMagicResistance(patient), 75);
	newHorizonsEquipment::beginTentRecipientActivation(*gameHandler, *battle(), *patient, BattleUnitTurnReason::TURN_QUEUE);
	EXPECT_EQ(battle()->battleGetMagicResistance(patient), before);
}

TEST_F(TentRiderTreatmentTest, ReapplyingSameHealthyPreparationDoesNotStack)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:shadowApothecary"));
	ASSERT_TRUE(treat());
	EXPECT_EQ(patient->tentRiders.apothecaryBasisPoints, 2200);
	const auto before = patient->tentRiders;
	newHorizonsEquipment::applyTentRider(*gameHandler, *battle(), tent, patient);
	EXPECT_EQ(patient->tentRiders, before);
	EXPECT_FALSE(battle()->battleGetFirstAidHealingPreview(tent, patient).usefulRider);
}

TEST_F(TentRiderTreatmentTest, ReducedTentActivationCannotManufactureFreshTimedRiders)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:shadowApothecary"));
	ASSERT_TRUE(battle()->battleGetFirstAidHealingPreview(tent, patient).usefulRider);
	ReducedExtraActivationState reduced;
	reduced.enabled = true;
	reduced.used = true;
	reduced.activeUnitId = tent->unitId();
	reduced.outputPercent = 50;
	battle()->setReducedExtraActivationState(BattleSide::ATTACKER, reduced);
	EXPECT_FALSE(battle()->battleGetFirstAidHealingPreview(tent, patient).usefulRider);
	newHorizonsEquipment::applyTentRider(*gameHandler, *battle(), tent, patient);
	EXPECT_TRUE(patient->tentRiders.empty());
}
TEST_F(TentRiderTreatmentTest, FractionalSanctuaryUsesExactSharedSpellResistanceBasisPoints)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:elementalSanctuary"));
	const auto before = battle()->battleGetMagicResistanceBasisPoints(patient);
	ASSERT_LT(before, 6500);
	auto changed = patient->acquireState();
	changed->tentRiders = newHorizonsEquipment::tentRiderGrant(FactionID::CONFLUX, 1);
	publish(*changed);
	EXPECT_EQ(battle()->battleGetMagicResistanceBasisPoints(patient), before + 1020);
	spells::BattleCast cast(battle(), defenderSideHero, spells::Mode::HERO, SpellID(SpellID::MAGIC_ARROW).toSpell());
	const auto mechanics = SpellID(SpellID::MAGIC_ARROW).toSpell()->battleMechanics(&cast);
	EXPECT_EQ(newHorizonsMetamagic::normalResistanceBasisPoints(*mechanics, patient), before + 1020);
}

}
