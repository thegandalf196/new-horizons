/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Ammo Cart and First Aid Tent hit markers and the revised Quartermaster table
// (private canon: Hit markers; proposals/siege-machine-perks-and-stores-20261208.md).
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsBallistaPerks.h"
#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/SupportMachineMarkers.h"
#include "../../../lib/battle/UnitShieldState.h"
#include "../../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/battles/BattleResultProcessor.h"
#include "../../../server/battles/SupportMachineSalvage.h"

namespace
{
constexpr auto MARKERS_QUARTERMASTER = "new-horizons:quartermaster";

class SupportMachineMarkersTest : public HeroCommandFixture
{
protected:
	virtual bool reinforced() const { return true; }
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		if(reinforced())
			return;
		JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
		perks.Struct().erase("supportMachinePolicy");
		perks.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
	}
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
class LegacySupportMachineMarkersTest : public SupportMachineMarkersTest
{
protected:
	bool reinforced() const override { return false; }
};
}

TEST_F(SupportMachineMarkersTest, CartAndTentStartWithSupplyAndPerkMarkers)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"wellStocked"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"reinforcedPavilion"});
	startBattle();
	// Basic Quartermaster: Supply 20 gives 4 + 2 markers; each health perk adds two.
	ASSERT_NE(machine(BattleSide::ATTACKER, true), nullptr);
	EXPECT_EQ(machine(BattleSide::ATTACKER, true)->getMaxHealth(), 8);
	EXPECT_EQ(machine(BattleSide::ATTACKER, false)->getMaxHealth(), 6);
	EXPECT_EQ(machine(BattleSide::DEFENDER, true)->getMaxHealth(), 6);
	EXPECT_EQ(machine(BattleSide::DEFENDER, false)->getMaxHealth(), 8);
	EXPECT_EQ(machine(BattleSide::DEFENDER, false)->getFirstHPleft(), 8);
	EXPECT_TRUE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::ATTACKER));
	EXPECT_TRUE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::DEFENDER));
}

TEST_F(SupportMachineMarkersTest, DirectSpellRemovesOneMarkerCounterBatteryTwoAndTicksNone)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	const auto * cart = machine(BattleSide::DEFENDER, true);
	ASSERT_NE(cart, nullptr);
	auto state = cart->acquireState();
	int64_t amount = 5000;
	battle::DamageContext spell;
	spell.origin = battle::DamageOrigin::HERO_SPELL;
	state->damageWithContext(amount, false, battle::DamageProvenance::OTHER, spell);
	EXPECT_EQ(amount, 1);
	EXPECT_EQ(state->getFirstHPleft(), 5);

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
	EXPECT_EQ(tent->getFirstHPleft(), 4);
}

TEST_F(SupportMachineMarkersTest, EachMeleeStrikeRemovesTwoMarkersEvenForOneRawDamage)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	const auto * cart = machine(BattleSide::DEFENDER, true);
	ASSERT_NE(cart, nullptr);
	auto first = cart->acquireState();
	battle::DamageContext melee;
	melee.machineMarkers = supportMachineMarkers::MELEE_MARKERS;
	int64_t amount = 1;
	first->damageWithContext(amount, false, battle::DamageProvenance::PHYSICAL_CREATURE, melee);
	EXPECT_EQ(amount, 2);
	battle()->updateUnit(cart->unitId(), first->save(), -amount);
	EXPECT_TRUE(battle()->machineMarkedThisAction(cart->unitId()));
	// A second melee strike in the same action removes another two markers.
	auto second = cart->acquireState();
	amount = 1;
	second->damageWithContext(amount, false, battle::DamageProvenance::PHYSICAL_CREATURE, melee);
	EXPECT_EQ(amount, 2);
	EXPECT_EQ(second->getFirstHPleft(), 2);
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
	battle::DamageContext melee;
	melee.machineMarkers = supportMachineMarkers::MELEE_MARKERS;
	int64_t amount = 100;
	state->damageWithContext(amount, false, battle::DamageProvenance::PHYSICAL_CREATURE, melee);
	EXPECT_EQ(amount, 0);
	EXPECT_FALSE(state->hasSparePart());
	battle()->updateUnit(cart->unitId(), state->save(), 0);
	EXPECT_FALSE(cart->hasSparePart());
	// The absorbed hit still counts as this action's hit on the Cart.
	EXPECT_TRUE(battle()->machineMarkedThisAction(cart->unitId()));
	supportMachineMarkers::startAction(*battle(), -1);
	state = cart->acquireState();
	amount = 100;
	state->damageWithContext(amount, false, battle::DamageProvenance::PHYSICAL_CREATURE, melee);
	EXPECT_EQ(amount, 2);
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
	EXPECT_EQ(cart->getMaxHealth(), before + 4);
	EXPECT_EQ(cart->getFirstHPleft(), before + 4);
	// A carried-over ledger entry cannot grant it twice.
	supportMachineSalvage::resolve(*gameHandler, *battle());
	EXPECT_EQ(cart->getMaxHealth(), before + 4);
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

TEST_F(SupportMachineMarkersTest, ForecastUsesStrikeModeForPhysicalAndMagicalAttacks)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	const auto * target = machine(BattleSide::DEFENDER, true);
	const auto * actor = creature(BattleSide::ATTACKER);
	ASSERT_NE(target, nullptr);
	ASSERT_NE(actor, nullptr);
	for(const bool ranged : {false, true})
		for(const bool physical : {false, true})
		{
			BattleAttackInfo attackInfo(actor, target, 0, ranged);
			attackInfo.physicalDamage = physical;
			const auto forecast = battle()->calculateDmgRange(attackInfo);
			EXPECT_EQ(forecast.damage.min, ranged ? 1 : 2);
			EXPECT_EQ(forecast.damage.max, ranged ? 1 : 2);
			EXPECT_EQ(forecast.kills.min, 0);
			EXPECT_EQ(forecast.kills.max, 0);
		}
	// Ordinary creatures retain ordinary health and damage calculations.
	const auto * ordinary = creature(BattleSide::DEFENDER);
	ASSERT_NE(ordinary, nullptr);
	EXPECT_FALSE(supportMachineMarkers::isMarkerMachine(*ordinary));
	EXPECT_GT(ordinary->getMaxHealth(), 4);
}

TEST_F(SupportMachineMarkersTest, DoubleMeleeStrikeRemovesFourMarkersThroughServer)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	auto * target = machine(BattleSide::DEFENDER, true);
	ASSERT_NE(target, nullptr);
	const BattleHex adjacent(target->getPosition().getX() - 1, target->getPosition().getY());
	ASSERT_EQ(battle()->battleGetStackByPos(adjacent), nullptr);
	auto * actor = addStack(BattleSide::ATTACKER, creatureByName("core:hobgoblinWolfRider"), adjacent, 1);
	const auto before = target->getAvailableHealth();
	beginCombat();
	ASSERT_TRUE(attack(actor, target->getPosition()));
	EXPECT_EQ(target->getAvailableHealth(), before - 4);
}

TEST_F(SupportMachineMarkersTest, GrandElfVolleyRemovesOneMarkerPerShotThroughServer)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	auto * target = machine(BattleSide::DEFENDER, true);
	ASSERT_NE(target, nullptr);
	auto * actor = addStack(BattleSide::ATTACKER, creatureByName("core:grandElf"), BattleHex(leftHex), 1);
	const auto before = target->getAvailableHealth();
	beginCombat();
	battle()->activeStack = actor->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeShotAttack(actor, target)));
	EXPECT_EQ(target->getAvailableHealth(), before - 2);
}

TEST_F(LegacySupportMachineMarkersTest, HistoricalCaptureKeepsOriginalCapacityAndMeleeDamage)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"wellStocked"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"reinforcedPavilion"});
	startBattle();
	EXPECT_FALSE(newHorizonsQuartermaster::usesReinforcedMachines(defenderSideHero));
	EXPECT_EQ(machine(BattleSide::ATTACKER, true)->getMaxHealth(), 4);
	EXPECT_EQ(machine(BattleSide::ATTACKER, false)->getMaxHealth(), 3);
	EXPECT_EQ(machine(BattleSide::DEFENDER, true)->getMaxHealth(), 3);
	EXPECT_EQ(machine(BattleSide::DEFENDER, false)->getMaxHealth(), 4);
	const auto * actor = creature(BattleSide::ATTACKER);
	const auto * target = machine(BattleSide::DEFENDER, true);
	ASSERT_NE(actor, nullptr);
	const BattleAttackInfo melee(actor, target, 0, false);
	EXPECT_EQ(battle()->calculateDmgRange(melee).damage.min, 1);
	EXPECT_EQ(supportMachineMarkers::attackMarkers(*battle(), actor, *target, false), 1);
}

TEST_F(LegacySupportMachineMarkersTest, BattleInProgressInAnOlderSaveKeepsItsSavedCapacity)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"wellStocked"});
	giveArtifact(defenderSideHero, ArtifactID::AMMO_CART, ArtifactPosition::MACH2);
	startBattle();
	const auto markerBonus = [](const Bonus * bonus) { return bonus->stacking == supportMachineMarkers::CAPACITY_STACKING; };
	const auto capacity = [&markerBonus](const CStack & stack)
	{
		int total = static_cast<int>(stack.unitType()->getMaxHealth());
		for(const auto & bonus : stack.getExportedBonusList())
			if(markerBonus(bonus.get())) total += bonus->val;
		return total;
	};
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		auto * cart = machine(side, true);
		ASSERT_NE(cart, nullptr);
		const int historical = side == BattleSide::ATTACKER ? 4 : 2;
		ASSERT_EQ(cart->getMaxHealth(), historical);
		// What format 1204 stored: the capacity bonus counted from the old creature Health of 2.
		cart->removeBonuses(CSelector(markerBonus));
		if(historical != supportMachineMarkers::LEGACY_BASE_MARKERS)
			cart->addNewBonus(supportMachineMarkers::capacityBonus(historical - supportMachineMarkers::LEGACY_BASE_MARKERS));
		for(const auto version : {ESerializationVersion::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS, ESerializationVersion::CURRENT})
		{
			CMemorySerializer wire;
			wire.oser.version = wire.iser.version = version;
			cart->serialize(wire.oser);
			CStack loaded;
			loaded.serialize(wire.iser);
			const bool legacy = version != ESerializationVersion::CURRENT;
			EXPECT_EQ(capacity(loaded), legacy ? historical : historical + 2) << static_cast<int>(version);
		}
	}
}

TEST_F(LegacySupportMachineMarkersTest, HistoricalSalvageStillAddsTwoMarkers)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::ADVANCED, {"swiftOrderlies", "fieldWorkshop"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	startBattle();
	const auto * cart = machine(BattleSide::ATTACKER, true);
	const auto * tent = machine(BattleSide::ATTACKER, false);
	ASSERT_NE(cart, nullptr);
	ASSERT_NE(tent, nullptr);
	const auto before = cart->getMaxHealth();
	destroy(*tent);
	supportMachineSalvage::resolve(*gameHandler, *battle());
	EXPECT_EQ(cart->getMaxHealth(), before + 2);
	EXPECT_EQ(cart->getFirstHPleft(), before + 2);
}

TEST_F(SupportMachineMarkersTest, CounterBatteryRunicBoltsUsesTwoMarkersForTheWholeShot)
{
	startGame();
	equip(attackerSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	equip(defenderSideHero, MasteryLevel::BASIC, {"swiftOrderlies"});
	constexpr auto warMachines = "new-horizons:warMachines";
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(warMachines)),
		MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	for(const auto * id : {"spellMarkedQuarry", "runicBolts", "counterBattery"})
		attackerSideHero->applyPerkSelection({warMachines, std::string(warMachines) + "." + id});
	giveArtifact(attackerSideHero, ArtifactID::BALLISTA, ArtifactPosition::MACH1);
	startBattle();
	const auto * target = machine(BattleSide::DEFENDER, true);
	const CStack * ballista = nullptr;
	for(const auto & stack : battle()->stacks)
		if(stack->unitSide() == BattleSide::ATTACKER && stack->creatureId() == CreatureID::BALLISTA)
			ballista = stack.get();
	ASSERT_NE(target, nullptr);
	ASSERT_NE(ballista, nullptr);
	const BattleAttackInfo shot(ballista, target, 0, true);
	ASSERT_TRUE(newHorizonsBallistaPerks::runicBolts(*battle(), shot));
	ASSERT_TRUE(battle()->battleIsCounterBatteryMachineTarget(ballista, target));
	const auto forecast = battle()->calculateDmgRange(shot);
	EXPECT_EQ(forecast.damage.min, 2);
	EXPECT_EQ(forecast.damage.max, 2);
	const auto before = target->getAvailableHealth();
	beginCombat();
	battle()->activeStack = ballista->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeShotAttack(ballista, target)));
	EXPECT_EQ(target->getAvailableHealth(), before - 2);
}
