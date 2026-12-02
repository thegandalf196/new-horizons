/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/FirstAidTargeting.h"
#include "../../../lib/battle/FirstAidTreatment.h"
#include "../../../lib/battle/SpellGroupChronology.h"
#include "../../../lib/battle/PhysicalAffliction.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../../lib/entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "../../../lib/GameSettings.h"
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
TEST(TentTreatmentBudget, WagonIsIndependentOfDirectSpecialtyBeforeOneFinalFloor)
{
	using newHorizonsEquipment::tentRawTreatment;
	EXPECT_EQ(tentRawTreatment(FactionID::NECROPOLIS, 60, 100, true, false, 50), 234);
	EXPECT_EQ(tentRawTreatment(FactionID::NECROPOLIS, 60, 100, true, true, 50), 117);
	EXPECT_EQ(tentRawTreatment(FactionID::NECROPOLIS, 60, 50, true, false, 50), 117);
	EXPECT_EQ(tentRawTreatment(FactionID::NECROPOLIS, 60, 25, true, true, 50), 29);
	EXPECT_EQ(tentRawTreatment(FactionID::NECROPOLIS, 25, 25, true, true, 12), 11);
	EXPECT_EQ(tentRawTreatment(FactionID::NECROPOLIS, 2147483647, 100, true, false, 50), 6603512264LL);
}
class FirstAidTriageTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		useRevisedOrders = true; // Current combat environment; spell/specialty captures stay suite-specific.
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}
	CStack * tent = nullptr;
	std::vector<CStack *> patients;
	bool embalmerPolicy = true;
	bool herbalPolicy = false;
	bool historicalGemPolicy = false;
	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		if(historicalGemPolicy)
			heroes["revisedSpecialties"].Struct().erase("sorceressOfEnroth");
		if(!embalmerPolicy)
			heroes["revisedSpecialties"].Struct().erase("embalmer");
		if(herbalPolicy)
		{
			auto & recovery = heroes["recoverySpecialties"];
			recovery["version"].Integer() = 1;
			auto & herbal = recovery["herbalSurgeon"];
			herbal["tentPercentPerLevel"].Integer() = 5;
			herbal["tentMaximumPercent"].Integer() = 100;
			herbal["regenerationPercentPerLevel"].Integer() = 0;
			herbal["regenerationMaximumPercent"].Integer() = 0;
		}
		heroes.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	}
	void prepare(bool triage = true, bool medic = false, const char * heroID = nullptr,
		const char * tentID = nullptr, const char * creature = "core:behemoth")
	{
		startGame();
		if(heroID)
			attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode(heroID)));
		const SecondarySkill machines(SecondarySkill::decode("new-horizons:quartermaster"));
		attackerSideHero->setSecSkillLevel(machines, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:quartermaster", "new-horizons:quartermaster.surgeon"});
		attackerSideHero->applyPerkSelection({"new-horizons:quartermaster", medic
			? "new-horizons:quartermaster.battlefieldMedic" : "new-horizons:quartermaster.fieldWorkshop"});
		if(triage)
			attackerSideHero->applyPerkSelection({"new-horizons:quartermaster", "new-horizons:quartermaster.triage"});
		const ArtifactID tentType = tentID ? ArtifactID(ArtifactID::decode(tentID)) : ArtifactID(ArtifactID::FIRST_AID_TENT);
		giveArtifact(attackerSideHero, tentType, ArtifactPosition::MACH3);
		attackerSideHero->clearSlots();
		for(int index = 0; index < 3; ++index)
			ASSERT_TRUE(attackerSideHero->setCreature(SlotID(index), creatureByName(creature), 10));
		startBattle();
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == BattleSide::ATTACKER)
			{
				if(stack->isFirstAidTent())
					tent = stack.get();
				else if(stack->creatureId() == creatureByName(creature))
					patients.push_back(stack.get());
			}
		ASSERT_NE(tent, nullptr);
		ASSERT_EQ(patients.size(), 3u);
		std::ranges::sort(patients, [](const CStack * left, const CStack * right) { return left->unitId() < right->unitId(); });
		beginCombat();
	}
	void checkWagonDirectSpecialty(const char * heroID)
	{
		ASSERT_NO_FATAL_FAILURE(prepare(false, false, heroID, "new-horizons:hospitallerPavilion"));
		attackerSideHero->level = 20;
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:royalSupplyWagon")), ArtifactPosition::MACH2);
		injure(patients[0], 100);
		EXPECT_EQ(newHorizonsEquipment::tentDirectTreatmentPercent(attackerSideHero, FactionID::CASTLE, true), 100);
		EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 100, true, patients[0]), 332);
		EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 50, true, patients[0]), 166);
		EXPECT_EQ(battle()->battleGetFirstAidCreatureHealingOutput(tent, patients[0]), 332);
		EXPECT_EQ(battle()->battleGetFirstAidCreatureHealingOutput(patients[1], patients[0]), 0);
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
	Bonus spellRecord(SpellID spell, BonusType type = BonusType::STACKS_SPEED, int value = -1)
	{
		Bonus effect(BonusDuration::N_TURNS, type, BonusSource::SPELL_EFFECT, value, BonusSourceID(spell));
		effect.turnsRemain = 3;
		return effect;
	}
	void effects(CStack * patient, std::vector<Bonus> added, bool refresh = false, std::vector<Bonus> removed = {})
	{
		SetStackEffect packet;
		packet.battleID = BattleID(0);
		(refresh ? packet.toUpdate : packet.toAdd).emplace_back(patient->unitId(), std::move(added));
		if(!removed.empty()) packet.toRemove.emplace_back(patient->unitId(), std::move(removed));
		gameHandler->sendAndApply(packet);
	}
	void physical(CStack * patient, SpellID spell, const char * kind, bool disabling)
	{
		auto effect = spellRecord(spell, disabling ? BonusType::NOT_ACTIVE : BonusType::STACKS_SPEED, disabling ? 1 : -1);
		Bonus marker(BonusDuration::PERMANENT, BonusType::PHYSICAL_AFFLICTION, BonusSource::SPELL_EFFECT, 0, BonusSourceID(spell));
		JsonNode data;
		data["kind"].String() = kind;
		data["applicationOrder"].Integer() = 0;
		marker.parameters = std::make_shared<BonusParameters>(data);
		effects(patient, {effect, marker});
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
TEST_F(FirstAidTriageTest, AutomaticPolicyPrefersPermanentCreatureOverSurvivorWounds)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false));
	injure(patients[0], 120);
	injure(patients[1], patients[1]->getMaxHealth());
	const auto choice = newHorizonsEquipment::chooseTentTreatment(*battle(), tent);
	ASSERT_TRUE(choice);
	EXPECT_EQ(choice->getTarget(battle()).front().unitValue, patients[1]);
}
TEST_F(FirstAidTriageTest, AutomaticPolicyTiesUseStableUnitIdAndPassesWithoutBenefit)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false));
	EXPECT_FALSE(newHorizonsEquipment::chooseTentTreatment(*battle(), tent));
	injure(patients[1], 120);
	injure(patients[0], 120);
	const auto choice = newHorizonsEquipment::chooseTentTreatment(*battle(), tent);
	ASSERT_TRUE(choice);
	EXPECT_EQ(choice->getTarget(battle()).front().unitValue, patients[0]);
}
TEST_F(FirstAidTriageTest, AutomaticPolicyAcceptsUsefulWardOnHealthyPatient)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, nullptr, "new-horizons:arcaneWardTent"));
	const auto choice = newHorizonsEquipment::chooseTentTreatment(*battle(), tent);
	ASSERT_TRUE(choice);
	EXPECT_EQ(choice->getTarget(battle()).front().unitValue, patients[0]);
	EXPECT_EQ(battle()->battleGetFirstAidHealingPreview(tent, patients[0]).totalHealedHP(), 0);
}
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

TEST_F(FirstAidTriageTest, VulnaviaSpecialtyIsCapturedAndBoundToNecropolisPavilion)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "new-horizons:vulnavia", "new-horizons:embalmersPavilion"));
	for(const auto [level, bonus] : {std::pair{1, 10}, {2, 12}, {20, 48}, {21, 50}, {99, 50}})
	{
		attackerSideHero->level = level;
		EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero), bonus);
	}
	EXPECT_EQ(newHorizonsHeroes::residualLifeThreshold(attackerSideHero), 0);
	EXPECT_EQ(newHorizonsHeroes::residualLifeLimit(attackerSideHero), 0);
	const auto text = attackerSideHero->getSpecialtyPresentation();
	EXPECT_EQ(text.name, "Embalmer");
	EXPECT_NE(text.description.find("+50%"), std::string::npos);
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:septienna")));
	EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero), 0);
	EXPECT_GT(newHorizonsHeroes::residualLifeThreshold(attackerSideHero), 0);
}
TEST_F(FirstAidTriageTest, VulnaviaWithAbsentCaptureHasNoInstalledDefaultSpecialty)
{
	embalmerPolicy = false;
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "new-horizons:vulnavia", "new-horizons:embalmersPavilion"));
	EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero), 0);
}
TEST_F(FirstAidTriageTest, VulnaviaDoesNotImproveOtherFactionOrUniversalTents)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "new-horizons:vulnavia", "new-horizons:hospitallerPavilion"));
	attackerSideHero->level = 1;
	EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero), 0);
	EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero, FactionID::NECROPOLIS), 10);
	EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero, FactionID::CASTLE), 0);
	EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero), 0);
}
TEST_F(FirstAidTriageTest, VulnaviaDoesNotImproveTheUniversalTent)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "new-horizons:vulnavia"));
	EXPECT_EQ(newHorizonsEquipment::embalmerTreatmentPercent(attackerSideHero), 0);
}
TEST_F(FirstAidTriageTest, VulnaviaLeavesOrdinaryRepairOutputAndLivingPenaltyIntact)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "new-horizons:vulnavia", "new-horizons:embalmersPavilion"));
	attackerSideHero->level = 1;
	EXPECT_EQ(battle()->battleGetFirstAidHealingOutput(tent), 150);
	EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 100, true, patients[0]), 82);
	EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 50, true, patients[0]), 41);
}
TEST_F(FirstAidTriageTest, VulnaviaMedicAndTriageShareCapturedSpecialtyWithoutRecursiveTreatment)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true, true, "new-horizons:vulnavia",
		"new-horizons:embalmersPavilion", "core:boneDragon"));
	attackerSideHero->level = 1;
	EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 100, true, patients[0]), 165);
	EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 50, true, patients[0]), 82);
	for(auto * patient : patients)
		injure(patient, patient->getMaxHealth() + 20);
	const auto primary = battle()->battleGetFirstAidHealingPreview(tent, patients[0]);
	const auto secondary = battle()->battleGetFirstAidHealingPreview(tent, patients[1], 50);
	const auto firstBefore = patients[0]->getAvailableHealth();
	const auto secondBefore = patients[1]->getAvailableHealth();
	const auto thirdBefore = patients[2]->getAvailableHealth();
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_EQ(patients[0]->getAvailableHealth() - firstBefore, primary.totalHealedHP());
	EXPECT_EQ(patients[1]->getAvailableHealth() - secondBefore, secondary.totalHealedHP());
	EXPECT_EQ(patients[2]->getAvailableHealth(), thirdBefore);
}

}

TEST_F(FirstAidTriageTest, RionDoesNotMultiplyRoyalWagonContribution)
{
	checkWagonDirectSpecialty("core:rion");
}
TEST_F(FirstAidTriageTest, HistoricalGemDoesNotMultiplyRoyalWagonContribution)
{
	historicalGemPolicy = true;
	checkWagonDirectSpecialty("core:gem");
}
TEST_F(FirstAidTriageTest, CapturedVerdishDoesNotMultiplyRoyalWagonContribution)
{
	herbalPolicy = true;
	checkWagonDirectSpecialty("core:verdish");
}
TEST_F(FirstAidTriageTest, VulnaviaAndRoyalWagonUseIndependentContributions)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, "new-horizons:vulnavia", "new-horizons:embalmersPavilion", "core:boneDragon"));
	attackerSideHero->level = 21;
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:royalSupplyWagon")), ArtifactPosition::MACH2);
	injure(patients[0], 100);
	EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 100, true, patients[0]), 234);
	// The callback subsequently adds Pavilion casualty efficiency to the remainder;
	// the direct pool itself remains exactly 234 before that allocation.
	EXPECT_EQ(newHorizonsEquipment::typedTentOutput(attackerSideHero, 50, true, patients[0]), 117);
}

TEST_F(FirstAidTriageTest, CastleCleansesOldestGroupAndDurationRefreshRetainsAge)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, nullptr, "new-horizons:hospitallerPavilion"));
	// Advanced Quartermaster (Supply 40) clears one group; ordering is checked one group at a time.
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")),
		MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(newHorizonsEquipment::tentScaling(attackerSideHero), 40);
	const auto slow = spellRecord(SpellID::SLOW);
	const auto curse = spellRecord(SpellID::CURSE, BonusType::ALWAYS_MINIMUM_DAMAGE, 1);
	effects(patients[0], {slow});
	effects(patients[0], {curse});
	effects(patients[0], {slow}, true);
	const auto plan = newHorizonsEquipment::tentIntrinsicCleanse(*battle(), tent, patients[0]);
	ASSERT_EQ(plan.removed.size(), 1u);
	EXPECT_EQ(plan.removed.front().sid.as<SpellID>(), SpellID(SpellID::SLOW));
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_FALSE(patients[0]->hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::SLOW)))));
	EXPECT_TRUE(patients[0]->hasBonusOfType(BonusType::ALWAYS_MINIMUM_DAMAGE));
}
TEST_F(FirstAidTriageTest, CastleReplacementRestartsAgeAndSameBatchTiesUseStableSpellId)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, nullptr, "new-horizons:hospitallerPavilion"));
	// Advanced Quartermaster (Supply 40) clears one group; ordering is checked one group at a time.
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")),
		MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(newHorizonsEquipment::tentScaling(attackerSideHero), 40);
	const auto slow = spellRecord(SpellID::SLOW);
	const auto curse = spellRecord(SpellID::CURSE, BonusType::ALWAYS_MINIMUM_DAMAGE, 1);
	effects(patients[0], {slow});
	effects(patients[0], {curse});
	effects(patients[0], {slow}, false, {slow});
	auto plan = newHorizonsEquipment::tentIntrinsicCleanse(*battle(), tent, patients[0]);
	ASSERT_EQ(plan.removed.size(), 1u);
	EXPECT_EQ(plan.removed.front().sid.as<SpellID>(), SpellID(SpellID::CURSE));
	effects(patients[1], {slow, curse});
	plan = newHorizonsEquipment::tentIntrinsicCleanse(*battle(), tent, patients[1]);
	ASSERT_EQ(plan.removed.size(), 1u);
	EXPECT_EQ(plan.removed.front().sid.as<SpellID>(), std::min(SpellID(SpellID::SLOW), SpellID(SpellID::CURSE)));
}
TEST_F(FirstAidTriageTest, FortressAutomaticPolicyProjectsAntidoteBeforeLivingSurgeon)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, nullptr, "new-horizons:witchDoctorsHut"));
	injure(patients[0], 100);
	injure(patients[1], 180);
	physical(patients[0], SpellID::POISON, "poison", false);
	physical(patients[0], SpellID::DISEASE, "disease", true);
	ASSERT_FALSE(patients[0]->canMove());
	const auto choice = newHorizonsEquipment::chooseTentTreatment(*battle(), tent);
	ASSERT_TRUE(choice);
	EXPECT_EQ(choice->getTarget(battle()).front().unitValue, patients[0]);
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_TRUE(patients[0]->canMove());
	EXPECT_TRUE(physicalAfflictions::enumerate(*patients[0]).empty());
}
TEST_F(FirstAidTriageTest, AutomaticPolicyDoesNotCreditSurgeonOnUndeadPatient)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, nullptr, "new-horizons:witchDoctorsHut", "core:boneDragon"));
	injure(patients[0], 50);
	injure(patients[1], 100);
	physical(patients[0], SpellID::DISEASE, "disease", true);
	const auto choice = newHorizonsEquipment::chooseTentTreatment(*battle(), tent);
	ASSERT_TRUE(choice);
	EXPECT_EQ(choice->getTarget(battle()).front().unitValue, patients[1]);
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_FALSE(patients[0]->canMove());
}

TEST_F(FirstAidTriageTest, CastleAtSixtyCleansesTwoStableTiedGroups)
{
	// Expert Quartermaster gives Supply 60, which clears two groups (owner decision, 2 December 2026).
	// A Siege bonus does not raise Supply.
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, nullptr, "new-horizons:hospitallerPavilion"));
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SIEGE_RATING, BonusSource::OTHER, 15, BonusSourceID()));
	ASSERT_EQ(newHorizonsEquipment::tentScaling(attackerSideHero), 60);
	effects(patients[0], {spellRecord(SpellID::SLOW), spellRecord(SpellID::WEAKNESS, BonusType::MORALE),
		spellRecord(SpellID::CURSE, BonusType::ALWAYS_MINIMUM_DAMAGE, 1)});
	const auto plan = newHorizonsEquipment::tentIntrinsicCleanse(*battle(), tent, patients[0]);
	ASSERT_EQ(plan.removed.size(), 2u);
	std::vector<SpellID> expected{SpellID::SLOW, SpellID::WEAKNESS, SpellID::CURSE};
	std::ranges::sort(expected);
	EXPECT_EQ(plan.removed[0].sid.as<SpellID>(), expected[0]);
	EXPECT_EQ(plan.removed[1].sid.as<SpellID>(), expected[1]);
	ASSERT_TRUE(treat(patients[0]));
	const auto remaining = battle()->getLocalSpellEffects(patients[0]->unitId());
	ASSERT_EQ(remaining.size(), 1u);
	EXPECT_EQ(remaining.front().sid.as<SpellID>(), expected[2]);
}
TEST(TentTreatmentBudget, HospitallerCleansesOneGroupFromSupplyTwentyFiveAndTwoFromSixty)
{
	EXPECT_EQ(newHorizonsEquipment::tentMagicalCleanseLimit(0), 0);
	EXPECT_EQ(newHorizonsEquipment::tentMagicalCleanseLimit(24), 0);
	EXPECT_EQ(newHorizonsEquipment::tentMagicalCleanseLimit(25), 1);
	EXPECT_EQ(newHorizonsEquipment::tentMagicalCleanseLimit(59), 1);
	EXPECT_EQ(newHorizonsEquipment::tentMagicalCleanseLimit(60), 2);
	EXPECT_EQ(newHorizonsEquipment::tentMagicalCleanseLimit(120), 2);
}
TEST(TentTreatmentBudget, HistoricalUnstampedGroupsTieByStableSpellId)
{
	Bonus slow(BonusDuration::N_TURNS, BonusType::STACKS_SPEED, BonusSource::SPELL_EFFECT, -1, BonusSourceID(SpellID(SpellID::SLOW)));
	Bonus curse = slow;
	curse.sid = BonusSourceID(SpellID(SpellID::CURSE));
	const auto groups = battle::spellGroupsOldestFirst({slow, curse, slow});
	ASSERT_EQ(groups.size(), 2u);
	EXPECT_LT(groups[0], groups[1]);
}

TEST_F(FirstAidTriageTest, AutomaticPolicyDoesNotCreditAntidoteOrSurgeonOnReducedActivation)
{
	ASSERT_NO_FATAL_FAILURE(prepare(false, false, nullptr, "new-horizons:witchDoctorsHut"));
	injure(patients[0], 50);
	injure(patients[1], 100);
	physical(patients[0], SpellID::POISON, "poison", false);
	physical(patients[0], SpellID::DISEASE, "disease", true);
	ReducedExtraActivationState reduced;
	reduced.enabled = true;
	reduced.used = true;
	reduced.activeUnitId = tent->unitId();
	reduced.outputPercent = 50;
	battle()->setReducedExtraActivationState(BattleSide::ATTACKER, reduced);
	const auto choice = newHorizonsEquipment::chooseTentTreatment(*battle(), tent);
	ASSERT_TRUE(choice);
	EXPECT_EQ(choice->getTarget(battle()).front().unitValue, patients[1]);
}

TEST_F(FirstAidTriageTest, HealthyPixiePrimaryAndInjuredTriagePatientBothReceiveSanctuary)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true, false, nullptr, "new-horizons:elementalSanctuary", "core:pixie"));
	BattleUnitsChanged holdRecipients;
	holdRecipients.battleID = BattleID(0);
	for(const auto * patient : patients)
	{
		auto state = patient->acquireState();
		state->movedThisRound = true;
		UnitChanges changed(patient->unitId(), UnitChanges::EOperation::UPDATE);
		changed.data = state->save();
		holdRecipients.changedStacks.push_back(std::move(changed));
	}
	gameHandler->sendAndApply(holdRecipients);
	injure(patients[1], 15);
	const auto primaryHealth = patients[0]->getAvailableHealth();
	const auto secondaryHealth = patients[1]->getAvailableHealth();
	const auto secondary = battle()->battleGetFirstAidHealingPreview(tent, patients[1], 50);
	ASSERT_TRUE(treat(patients[0]));
	EXPECT_EQ(patients[0]->getAvailableHealth(), primaryHealth);
	EXPECT_EQ(patients[0]->tentRiders.sanctuaryBasisPoints, 2200);
	EXPECT_EQ(patients[1]->getAvailableHealth() - secondaryHealth, secondary.totalHealedHP());
	EXPECT_EQ(patients[1]->tentRiders.sanctuaryBasisPoints, 2200);
	EXPECT_TRUE(patients[2]->tentRiders.empty());
}
