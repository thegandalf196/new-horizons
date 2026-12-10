/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Ammo Cart and First Aid Tent hit markers and the revised Quartermaster table
// (private canon: Hit markers; proposals/siege-machine-perks-and-stores-20261208.md).
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/SupportMachineMarkers.h"
#include "../../../lib/battle/UnitShieldState.h"
#include "../../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../server/battles/BattleResultProcessor.h"
#include "../../../server/battles/SupportMachineSalvage.h"

namespace
{
constexpr auto MARKERS_QUARTERMASTER = "new-horizons:quartermaster";

class SupportMachineMarkersTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}
	/// Both heroes get the rank and perks (each perk id after "quartermaster."), a Cart and a Tent.
	void equip(CGHeroInstance * hero, MasteryLevel::Type rank, std::initializer_list<const char *> perks)
	{
		hero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(MARKERS_QUARTERMASTER)), rank, ChangeValueMode::ABSOLUTE);
		for(const auto * perk : perks)
			hero->applyPerkSelection({MARKERS_QUARTERMASTER, std::string("new-horizons:quartermaster.") + perk});
		giveArtifact(hero, ArtifactID::AMMO_CART, ArtifactPosition::MACH2);
		giveArtifact(hero, ArtifactID::FIRST_AID_TENT, ArtifactPosition::MACH3);
	}
	CStack * machine(BattleSide side, bool cart) const
	{
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == side && (cart ? stack->isAmmoCart() : stack->isFirstAidTent()))
				return stack.get();
		return nullptr;
	}
	const CStack * creature(BattleSide side) const
	{
		for(const auto & stack : battle()->stacks)
			if(stack->unitSide() == side && !stack->hasBonusOfType(BonusType::SIEGE_WEAPON))
				return stack.get();
		return nullptr;
	}
	/// Applies a hit through the battle, as the server does, so the action ledger records it.
	void destroy(const CStack & unit)
	{
		auto state = unit.acquireState();
		const auto removed = supportMachineMarkers::destroy(*state);
		battle()->updateUnit(unit.unitId(), state->save(), -removed);
	}
};
}

TEST_F(SupportMachineMarkersTest, CartAndTentStartWithSupplyAndPerkMarkers)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"wellStocked"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"reinforcedPavilion"});
	startBattle();
	// Basic Quartermaster: Supply 20, so 2 + 1 markers; each perk adds one to its machine.
	ASSERT_NE(machine(BattleSide::ATTACKER, true), nullptr);
	EXPECT_EQ(machine(BattleSide::ATTACKER, true)->getMaxHealth(), 4);
	EXPECT_EQ(machine(BattleSide::ATTACKER, false)->getMaxHealth(), 3);
	EXPECT_EQ(machine(BattleSide::DEFENDER, true)->getMaxHealth(), 3);
	EXPECT_EQ(machine(BattleSide::DEFENDER, false)->getMaxHealth(), 4);
	EXPECT_EQ(machine(BattleSide::DEFENDER, false)->getFirstHPleft(), 4);
	EXPECT_TRUE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::ATTACKER));
	EXPECT_TRUE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::DEFENDER));
}

TEST_F(SupportMachineMarkersTest, AHitRemovesOneMarkerAndTicksNone)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	const auto * cart = machine(BattleSide::DEFENDER, true);
	ASSERT_NE(cart, nullptr);
	auto state = cart->acquireState();
	int64_t amount = 5000;
	state->damage(amount);
	EXPECT_EQ(amount, 1);
	EXPECT_EQ(state->getFirstHPleft(), 2);

	battle::DamageContext periodic;
	periodic.origin = battle::DamageOrigin::PERIODIC;
	amount = 5000;
	state->damageWithContext(amount, false, battle::DamageProvenance::OTHER, periodic);
	EXPECT_EQ(amount, 0);

	battle::DamageContext counterBattery;
	counterBattery.machineMarkers = supportMachineMarkers::COUNTER_BATTERY_MARKERS;
	auto tent = machine(BattleSide::DEFENDER, false)->acquireState();
	amount = 5000;
	tent->damageWithContext(amount, false, battle::DamageProvenance::PHYSICAL_CREATURE, counterBattery);
	EXPECT_EQ(amount, 2);
	EXPECT_EQ(tent->getFirstHPleft(), 1);
}

TEST_F(SupportMachineMarkersTest, EachStrikeRemovesOneMarker)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	const auto * cart = machine(BattleSide::DEFENDER, true);
	ASSERT_NE(cart, nullptr);
	auto first = cart->acquireState();
	int64_t amount = 100;
	first->damage(amount);
	EXPECT_EQ(amount, 1);
	battle()->updateUnit(cart->unitId(), first->save(), -amount);
	EXPECT_TRUE(battle()->machineMarkedThisAction(cart->unitId()));
	// A second strike in the same action (e.g. double strike) removes a second hit marker.
	auto second = cart->acquireState();
	amount = 100;
	second->damage(amount);
	EXPECT_EQ(amount, 1);
	EXPECT_EQ(second->getFirstHPleft(), 1);
	// The next action starts a fresh ledger.
	supportMachineMarkers::startAction(*battle(), -1);
	EXPECT_FALSE(battle()->machineMarkedThisAction(cart->unitId()));
}

TEST_F(SupportMachineMarkersTest, SparePartsAbsorbsEachMachinesFirstHit)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::ADVANCED, {"swiftOrderlies", "readyReserves"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	ASSERT_TRUE(newHorizonsQuartermaster::hasPerk(attackerSideHero, newHorizonsQuartermaster::Perk::SpareParts));
	auto * cart = machine(BattleSide::ATTACKER, true);
	ASSERT_NE(cart, nullptr);
	EXPECT_TRUE(cart->hasSparePart());
	EXPECT_TRUE(machine(BattleSide::ATTACKER, false)->hasSparePart());
	EXPECT_FALSE(machine(BattleSide::DEFENDER, true)->hasSparePart());
	EXPECT_EQ(supportMachineMarkers::aiTargetValue(*cart, 1), 0.0f);
	EXPECT_GT(supportMachineMarkers::aiTargetValue(*machine(BattleSide::DEFENDER, true), 1), 0.0f);

	auto state = cart->acquireState();
	int64_t amount = 100;
	state->damage(amount);
	EXPECT_EQ(amount, 0);
	EXPECT_FALSE(state->hasSparePart());
	battle()->updateUnit(cart->unitId(), state->save(), 0);
	EXPECT_FALSE(cart->hasSparePart());
	// The absorbed hit still counts as this action's hit on the Cart.
	EXPECT_TRUE(battle()->machineMarkedThisAction(cart->unitId()));
	supportMachineMarkers::startAction(*battle(), -1);
	state = cart->acquireState();
	amount = 100;
	state->damage(amount);
	EXPECT_EQ(amount, 1);
}

TEST_F(SupportMachineMarkersTest, FactionCartDoesNotSupplyUnlimitedAmmoAndEndsStandingWhenDestroyed)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	const auto * cart = machine(BattleSide::ATTACKER, true);
	const auto * shooter = creature(BattleSide::ATTACKER);
	ASSERT_NE(cart, nullptr);
	ASSERT_NE(shooter, nullptr);
	EXPECT_FALSE(battle()->battleUnitHasAmmoCart(shooter));
	EXPECT_TRUE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::ATTACKER));
	destroy(*cart);
	EXPECT_FALSE(cart->alive());
	EXPECT_FALSE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::ATTACKER));
	EXPECT_FALSE(battle()->battleUnitHasAmmoCart(shooter));
	EXPECT_TRUE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::DEFENDER));
}

TEST_F(SupportMachineMarkersTest, SalvageCrewReinforcesTheSurvivorOnce)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::ADVANCED, {"swiftOrderlies", "fieldWorkshop"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	ASSERT_TRUE(newHorizonsQuartermaster::hasPerk(attackerSideHero, newHorizonsQuartermaster::Perk::SalvageCrew));
	const auto * tent = machine(BattleSide::ATTACKER, false);
	const auto * cart = machine(BattleSide::ATTACKER, true);
	ASSERT_NE(tent, nullptr);
	ASSERT_NE(cart, nullptr);
	const auto before = cart->getMaxHealth();
	destroy(*tent);
	supportMachineSalvage::resolve(*gameHandler, *battle());
	EXPECT_EQ(cart->getMaxHealth(), before + 2);
	EXPECT_EQ(cart->getFirstHPleft(), before + 2);
	// A carried-over ledger entry cannot grant it twice.
	supportMachineSalvage::resolve(*gameHandler, *battle());
	EXPECT_EQ(cart->getMaxHealth(), before + 2);
}

TEST_F(SupportMachineMarkersTest, DestroyedMachinesAreLostUnlessRecoveryTeamsRestoresThem)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::EXPERT, {"surgeon", "battlefieldMedic", "triage"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	ASSERT_TRUE(newHorizonsQuartermaster::hasPerk(attackerSideHero, newHorizonsQuartermaster::Perk::RecoveryTeams));
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		for(const bool cart : {true, false})
			destroy(*machine(side, cart));
	EXPECT_TRUE(CasualtiesAfterBattle(*battle(), BattleSide::ATTACKER, true, true).removedWarMachines.empty());
	EXPECT_EQ(CasualtiesAfterBattle(*battle(), BattleSide::ATTACKER, false, false).removedWarMachines.size(), 2);
	// Without the perk a destroyed Cart (its MACH2 variant slot) and Tent are lost whatever the outcome.
	const auto lost = CasualtiesAfterBattle(*battle(), BattleSide::DEFENDER, true, true).removedWarMachines;
	ASSERT_EQ(lost.size(), 2);
	EXPECT_TRUE(std::ranges::any_of(lost, [](const auto & slot) { return slot.slot == ArtifactPosition::MACH2; }));
	EXPECT_TRUE(std::ranges::any_of(lost, [](const auto & slot) { return slot.slot == ArtifactPosition::MACH3; }));
}

TEST_F(SupportMachineMarkersTest, ContactsDiscountsCartsAndTentsOnly)
{
	startGame();
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(MARKERS_QUARTERMASTER)),
		MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({MARKERS_QUARTERMASTER, "new-horizons:quartermaster.surgeon"});
	using newHorizonsQuartermaster::machinePrice;
	EXPECT_EQ(machinePrice(attackerSideHero, ArtifactID::AMMO_CART, 1000), 750);
	EXPECT_EQ(machinePrice(attackerSideHero, ArtifactID::FIRST_AID_TENT, 1000), 750);
	EXPECT_EQ(machinePrice(attackerSideHero, ArtifactID::BALLISTA, 1000), 1000);
	EXPECT_EQ(machinePrice(defenderSideHero, ArtifactID::AMMO_CART, 1000), 1000);
}
