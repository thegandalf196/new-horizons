/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/FirstAidTreatment.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include <array>
namespace
{
TEST(TentTreatmentBudget, EveryFactionMatchesLinearPrototypeAndExpertOutput)
{
	constexpr std::array<std::array<int, 6>, 9> expected{{
		{{40,90,140,190,240,160}}, {{35,87,140,192,245,161}},
		{{32,82,132,182,232,152}}, {{28,73,118,163,208,136}},
		{{30,80,130,180,230,150}}, {{30,80,130,180,230,150}},
		{{42,84,127,169,212,144}}, {{38,88,138,188,238,158}},
		{{34,86,139,191,244,160}}
	}};
	constexpr std::array<int, 6> siege{0,25,50,75,100,60};
	for(int faction = 0; faction < 9; ++faction)
		for(size_t index = 0; index < siege.size(); ++index)
		{
			SCOPED_TRACE(std::to_string(faction) + "/" + std::to_string(siege[index]));
			EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID(faction), siege[index], 100), expected[faction][index]);
		}
}
TEST(TentTreatmentBudget, EmbalmerSpecialtyScalesDirectPoolBeforeCasualtyRemainder)
{
	const auto levelOne = newHorizonsEquipment::tentRawTreatment(FactionID::NECROPOLIS, 60, 100, false, false, 10);
	EXPECT_EQ(levelOne, 165);
	EXPECT_EQ(newHorizonsEquipment::tentPoolWithCasualtyBonus(levelOne, 30, 75), 266);
	EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID::NECROPOLIS, 60, 100, false, false, 50), 225);
	EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID::NECROPOLIS, 60, 100, false, true, 10), 82);
	EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID::NECROPOLIS, 60, 50, false, false, 10), 82);
	EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID::NECROPOLIS, 25, 25, false, true, 12), 11);
}
TEST(TentTreatmentBudget, SupplyUsesSiegeZeroBaseAndReducedActivationBeforeCasualtyBonus)
{
	EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID::CASTLE, 60, 100, true), 172);
	EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID::CASTLE, 60, 50, true), 86);
	EXPECT_EQ(newHorizonsEquipment::tentRawTreatment(FactionID::NECROPOLIS, 60, 100, false, true), 75);
	EXPECT_EQ(newHorizonsEquipment::tentPoolWithCasualtyBonus(150, 30, 50), 210);
	EXPECT_EQ(newHorizonsEquipment::tentPoolWithCasualtyBonus(150, 30, 75), 240);
	EXPECT_EQ(newHorizonsEquipment::tentPoolWithCasualtyBonus(150, 0, 75), 262);
	EXPECT_EQ(newHorizonsEquipment::tentPoolWithCasualtyBonus(75, 30, 75), 108);
}
class FirstAidTriageTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}
	CStack * tent = nullptr;
	std::vector<CStack *> patients;
	void prepare(bool triage = true, bool medic = false)
	{
		startGame();
		const SecondarySkill machines(SecondarySkill::decode("new-horizons:warMachines"));
		attackerSideHero->setSecSkillLevel(machines, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:warMachines", "new-horizons:warMachines.surgeon"});
		attackerSideHero->applyPerkSelection({"new-horizons:warMachines", medic
			? "new-horizons:warMachines.battlefieldMedic" : "new-horizons:warMachines.fieldWorkshop"});
		if(triage)
			attackerSideHero->applyPerkSelection({"new-horizons:warMachines", "new-horizons:warMachines.triage"});
		giveArtifact(attackerSideHero, ArtifactID::FIRST_AID_TENT, ArtifactPosition::MACH3);
		attackerSideHero->clearSlots();
		for(int index = 0; index < 3; ++index)
			ASSERT_TRUE(attackerSideHero->setCreature(SlotID(index), creatureByName("core:behemoth"), 10));
		startBattle();
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == BattleSide::ATTACKER)
			{
				if(stack->isFirstAidTent())
					tent = stack.get();
				else if(stack->creatureId() == creatureByName("core:behemoth"))
					patients.push_back(stack.get());
			}
		ASSERT_NE(tent, nullptr);
		ASSERT_EQ(patients.size(), 3u);
		std::ranges::sort(patients, [](const CStack * left, const CStack * right) { return left->unitId() < right->unitId(); });
		beginCombat();
	}
	void injure(CStack * patient, int64_t damage)
	{
		auto changed = patient->acquireState();
		changed->damage(damage);
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		UnitChanges update(patient->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = changed->save();
		update.healthDelta = -damage;
		pack.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(pack);
	}
	bool treat(CStack * patient)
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
TEST_F(FirstAidTriageTest, StandardTentTreatsPrimaryAndOnlyMostInjuredOtherPatient)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	injure(patients[0], 120);
	injure(patients[1], 180);
	injure(patients[2], 100);
	EXPECT_EQ(battle()->battleGetFirstAidTriageTarget(tent, patients[0]), patients[1]);
	const auto before = patients[1]->getAvailableHealth();
	const auto untouched = patients[2]->getAvailableHealth();
	const auto preview = battle()->battleGetFirstAidHealingPreview(tent, patients[1], 50);
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_EQ(patients[1]->getAvailableHealth() - before, preview.totalHealedHP());
	EXPECT_EQ(patients[2]->getAvailableHealth(), untouched);
}
TEST_F(FirstAidTriageTest, EqualInjuryUsesStableUnitIdAndNeverPrimary)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(auto * patient : patients)
		injure(patient, 100);
	EXPECT_EQ(battle()->battleGetFirstAidTriageTarget(tent, patients[0]), patients[1]);
	EXPECT_EQ(battle()->battleGetFirstAidTriageTarget(tent, patients[2]), patients[0]);
}
TEST_F(FirstAidTriageTest, HealthyAlternativeGivesNoSecondTreatment)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	injure(patients[0], 100);
	EXPECT_EQ(battle()->battleGetFirstAidTriageTarget(tent, patients[0]), nullptr);
}
TEST_F(FirstAidTriageTest, MissingTriagePreservesStandardTentSinglePatient)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false));
	injure(patients[0], 100);
	injure(patients[1], 180);
	EXPECT_EQ(battle()->battleGetFirstAidTriageTarget(tent, patients[0]), nullptr);
	const auto before = patients[1]->getAvailableHealth();
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_EQ(patients[1]->getAvailableHealth(), before);
}
TEST_F(FirstAidTriageTest, BattlefieldMedicAppliesToBothPoolsWithoutAnotherTriage)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true, true));
	for(auto * patient : patients)
		injure(patient, patient->getMaxHealth() + 20);
	const auto primaryBefore = patients[0]->getAvailableHealth();
	const auto secondaryBefore = patients[1]->getAvailableHealth();
	const auto thirdBefore = patients[2]->getAvailableHealth();
	const auto first = battle()->battleGetFirstAidHealingPreview(tent, patients[0]);
	const auto second = battle()->battleGetFirstAidHealingPreview(tent, patients[1], 50);
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_EQ(patients[0]->getAvailableHealth() - primaryBefore, first.totalHealedHP());
	EXPECT_EQ(patients[1]->getAvailableHealth() - secondaryBefore, second.totalHealedHP());
	EXPECT_EQ(patients[2]->getAvailableHealth(), thirdBefore);
	EXPECT_GT(first.restoredCount, 0);
	EXPECT_GT(second.restoredCount, 0);
}
TEST_F(FirstAidTriageTest, FieldWorkshopRepairDoesNotTriggerTriage)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	injure(tent, 10);
	injure(patients[0], 180);
	const auto before = patients[0]->getAvailableHealth();
	ASSERT_TRUE(treat(tent));
	EXPECT_EQ(patients[0]->getAvailableHealth(), before);
}

}
