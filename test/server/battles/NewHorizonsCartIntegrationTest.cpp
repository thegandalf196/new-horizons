/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Standing Cart effects (siege machine rework slice B1), at 0 and 60 Supply; the
// private handoff's Faction-Cart-Mechanics notes give every expected value.
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/ForceArrowPush.h"
#include "../../../lib/battle/NewHorizonsStun.h"
#include "../../../server/battles/BattleCartIgnition.h"
#include "../../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../../lib/battle/SupportMachineMarkers.h"
#include "../../../lib/battle/PhysicalPoison.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/ProjectedUnitEnvironmentState.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/NewHorizonsMagicArrow.h"
#include "../../../lib/spells/MagicalDamageReduction.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../server/battles/BattleCartEffects.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"

namespace
{
class CartIntegration : public HeroCommandFixture
{
protected:
	CStack * archer = nullptr;
	void SetUp() override
	{
		useRevisedOrders = true; // Current combat environment; spell/specialty captures stay suite-specific.
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}
	/// The attacker's hero holds the Cart and \p creature; the defender has \p enemy (50).
	void prepare(const char * artifact, const char * creature = "core:archer", bool expert = true,
		const char * enemy = "core:pikeman", int attackerSpellPower = 0)
	{
		startGame();
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:warMachines")),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		// Cart benefits scale with Supply: Expert Quartermaster gives 60, none gives 0.
		if(expert)
			attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		if(attackerSpellPower > 0)
			setSpellPowerRating(attackerSideHero, attackerSpellPower);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), ArtifactPosition::MACH2);
		attackerSideHero->clearSlots();
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName(creature), 20));
		defenderSideHero->clearSlots();
		ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName(enemy), 50));
		startBattle();
		for(const auto & unit : battle()->stacks)
			if(unit->unitSide() == BattleSide::ATTACKER && unit->creatureId() == creatureByName(creature))
				archer = unit.get();
		ASSERT_NE(archer, nullptr);
		ASSERT_EQ(newHorizonsCartEffects::cartScaling(attackerSideHero), expert ? 60 : 0);
		ASSERT_TRUE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::ATTACKER));
	}
	void nextRound()
	{
		BattleNextRound next;
		next.battleID = battle()->getBattleID();
		gameState()->apply(next);
	}
	const CStack * enemyStack() const
	{
		for(const auto & unit : battle()->stacks)
			if(unit->unitSide() == BattleSide::DEFENDER && unit->alive() && !unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
				return unit.get();
		return nullptr;
	}
	/// Kills \p creatures of \p unit through the battle's unit update, as the server does.
	void kill(const battle::Unit & unit, int creatures)
	{
		auto state = unit.acquireState();
		int64_t lost = static_cast<int64_t>(unit.getMaxHealth()) * creatures;
		state->damage(lost);
		battle()->updateUnit(unit.unitId(), state->save(), -lost);
	}
	void destroyCart()
	{
		const auto * cart = supportMachineMarkers::cartUnit(*battle(), BattleSide::ATTACKER);
		ASSERT_NE(cart, nullptr);
		auto state = cart->acquireState();
		const auto removed = supportMachineMarkers::destroy(*state);
		battle()->updateUnit(cart->unitId(), state->save(), -removed);
		ASSERT_FALSE(supportMachineMarkers::cartStanding(static_cast<const IBattleInfo &>(*battle()), BattleSide::ATTACKER));
	}
};
class CartIntegrationSupply : public CartIntegration, public ::testing::WithParamInterface<bool>
{
};

TEST_P(CartIntegrationSupply, WagonAddsSpeedAndInitiativeOnceUntilItIsDestroyed)
{
	const bool expert = GetParam();
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:royalSupplyWagon", "core:archer", expert, "core:archer"));
	const int wagon = expert ? 2 : 1;
	EXPECT_EQ(archer->cartPassives().speed, wagon);
	const auto initiative = archer->getInitiative();
	const auto movement = archer->getMovementRange(0);
	const auto * enemy = enemyStack();
	ASSERT_NE(enemy, nullptr);
	EXPECT_EQ(initiative, enemy->getInitiative() + wagon); // the same archers, once
	const auto queuePosition = [this](uint32_t id)
	{
		std::vector<battle::Units> order;
		battle()->battleGetTurnOrder(order, 100, 1);
		int index = 0;
		for(const auto & turn : order)
			for(const auto * unit : turn)
			{
				if(unit->unitId() == id) return index;
				++index;
			}
		return -1;
	};
	EXPECT_LT(queuePosition(archer->unitId()), queuePosition(enemy->unitId()));
	ASSERT_NO_FATAL_FAILURE(destroyCart());
	EXPECT_EQ(archer->cartPassives().speed, 0);
	EXPECT_EQ(archer->getInitiative(), initiative - wagon);
	EXPECT_EQ(archer->getMovementRange(0), movement - wagon);
	EXPECT_EQ(archer->getInitiative(), enemy->getInitiative()); // the queue reads the live value
	for(const auto & unit : battle()->stacks)
	{
		if(unit->unitSide() == BattleSide::ATTACKER && unit->isAmmoCart())
		{
			EXPECT_FALSE(unit->alive());
		}
	}
}
TEST_P(CartIntegrationSupply, DrumAddsTheRoundsAttackUntilItIsDestroyed)
{
	const bool expert = GetParam();
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:musterDrum", "core:archer", expert));
	while(battle()->getRound() < 1) nextRound();
	EXPECT_EQ(archer->cartPassives().attack, 1);
	while(battle()->getRound() < 5) nextRound();
	const int drum = expert ? 8 : 5;
	EXPECT_EQ(archer->cartPassives().attack, drum);
	const auto attack = archer->getAttack(false);
	EXPECT_EQ(archer->cartPassives().speed, 0);
	ASSERT_NO_FATAL_FAILURE(destroyCart());
	EXPECT_EQ(archer->getAttack(false), attack - drum);
}
TEST_P(CartIntegrationSupply, PrismSuppressesTheConfiguredFireballVulnerability)
{
	const bool expert = GetParam();
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:elementalPrism", "core:waterElemental", expert));
	EXPECT_EQ(newHorizonsEquipment::manufacture(attackerSideHero, ArtifactPosition::MACH2), FactionID::CONFLUX);
	EXPECT_EQ(archer->cartPassives().vulnerabilitySuppressionBasisPoints, expert ? 5500 : 2500);
	const auto * fireball = SpellID(SpellID::FIREBALL).toSpell();
	const auto adjust = [&]() { return fireball->adjustRawDamage(nullptr, archer, 100, 0, 0, 100, false, false, false); };
	EXPECT_EQ(adjust(), expert ? 145 : 175);
	const auto snapshot = battle::ProjectedUnitEnvironmentState::capture(*battle());
	EXPECT_EQ(snapshot.inputs(BattleSide::ATTACKER).cart.faction, FactionID::CONFLUX);
	ASSERT_NO_FATAL_FAILURE(destroyCart());
	EXPECT_EQ(adjust(), 200);
}
TEST_P(CartIntegrationSupply, ReliquaryTurnsKillsIntoSpellPowerLostWithTheReliquary)
{
	const bool expert = GetParam();
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:soulReliquary", "core:skeleton", expert, "core:pikeman", 140));
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).reliquaryBaseSpellPower,
		attackerSideHero->getPrimSkillLevel(PrimarySkill::SPELL_POWER));
	ASSERT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::SPELL_POWER), 7);
	const auto * enemy = enemyStack();
	ASSERT_NE(enemy, nullptr);
	kill(*enemy, 10);
	kill(*enemy, 20); // individual losses of a surviving stack count
	ASSERT_TRUE(enemy->alive());
	kill(*archer, 3); // own losses do not
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).reliquarySouls, 30);
	EXPECT_EQ(newHorizonsCartEffects::reliquarySpellPower(*battle(), *attackerSideHero), expert ? 3 : 1);
	const auto * arrow = SpellID(SpellID::MAGIC_ARROW).toSpell();
	const auto castPower = [&]
	{
		const spells::BattleCast probe(battle(), attackerSideHero, spells::Mode::HERO, arrow);
		return arrow->battleMechanics(&probe)->getEffectPower();
	};
	EXPECT_EQ(castPower(), 20 * (7 + (expert ? 3 : 1))) << "a gained point is worth a point of the hero";
	ASSERT_NO_FATAL_FAILURE(destroyCart());
	EXPECT_EQ(newHorizonsCartEffects::reliquarySpellPower(*battle(), *attackerSideHero), 0);
	EXPECT_EQ(castPower(), 140);
	kill(*enemy, 5);
	EXPECT_EQ(battle()->getCartEffectState(BattleSide::ATTACKER).reliquarySouls, 30);
}
TEST_P(CartIntegrationSupply, ReliquaryAddsNoMagicArrowOvercharge)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:soulReliquary", "core:skeleton", GetParam(), "core:pikeman", 160));
	const SpellID arrow(SpellID::MAGIC_ARROW);
	const auto & rules = battle()->getMagicRules();
	ASSERT_TRUE(newHorizonsMagic::magicArrowOverchargeEnabled(rules, arrow));
	const auto * enemy = enemyStack();
	ASSERT_NE(enemy, nullptr);
	kill(*enemy, 30);
	const int gained = newHorizonsCartEffects::reliquarySpellPower(*battle(), *attackerSideHero);
	// With the gained Spell Power the limit would be one level higher than an accepted cast.
	ASSERT_EQ(newHorizonsMagic::magicArrowMaxOvercharge(rules, arrow, attackerSideHero->getEffectPower(arrow.toSpell()) + 20 * gained), 5);
	const int maximum = newHorizonsMagic::magicArrowMaxOvercharge(rules, arrow, *attackerSideHero);
	EXPECT_EQ(maximum, 4);
	EXPECT_TRUE(newHorizonsMagic::magicArrowSelectionValid(rules, arrow, attackerSideHero, 0, maximum));
	EXPECT_FALSE(newHorizonsMagic::magicArrowSelectionValid(rules, arrow, attackerSideHero, 0, maximum + 1));
}
TEST_P(CartIntegrationSupply, CapacitorShredStacksAndOutlastsTheCapacitor)
{
	const bool expert = GetParam();
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:arcaneCapacitor", "core:mage", expert));
	const auto * enemy = enemyStack();
	ASSERT_NE(enemy, nullptr);
	const int shred = expert ? 1100 : 500;
	BattleAttackInfo shot(archer, enemy, 0, true);
	const auto hit = newHorizonsCartEffects::primaryHit(*battle(), shot, 10);
	EXPECT_EQ(hit.capacitorShred, shred);
	BattleAttackInfo melee(archer, enemy, 0, false);
	EXPECT_EQ(newHorizonsCartEffects::primaryHit(*battle(), melee, 10).capacitorShred, 0);
	EXPECT_EQ(newHorizonsCartEffects::primaryHit(*battle(), shot, 0).capacitorShred, 0); // a shot that removes nothing
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), hit);
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), hit);
	EXPECT_EQ(battle()->battleGetUnitByID(hit.target)->magicalProtectionShredBasisPoints(), 2 * shred);
	// 50% reduction: the shred restores its points of the raw damage, never past it.
	EXPECT_EQ(spells::applyMagicalProtectionShred(*battle()->battleGetUnitByID(hit.target), 1000, 500), 500 + 2 * shred / 10);
	EXPECT_EQ(spells::applyMagicalProtectionShred(*battle()->battleGetUnitByID(hit.target), 1000, 990), 1000);
	EXPECT_EQ(spells::applyMagicalProtectionShred(*battle()->battleGetUnitByID(hit.target), 1000, 1200), 1200);
	ASSERT_NO_FATAL_FAILURE(destroyCart());
	EXPECT_EQ(battle()->battleGetUnitByID(hit.target)->magicalProtectionShredBasisPoints(), 2 * shred);
	EXPECT_EQ(newHorizonsCartEffects::primaryHit(*battle(), shot, 10).capacitorShred, 0);
	// The shred is unit state: it survives the unit's JSON round trip.
	auto copy = battle()->battleGetUnitByID(hit.target)->acquireState();
	auto restored = battle()->battleGetUnitByID(hit.target)->acquireState();
	restored->capacitorShredBasisPoints = 0;
	restored->load(copy->save());
	EXPECT_EQ(restored->capacitorShredBasisPoints, 2 * shred);
}
INSTANTIATE_TEST_SUITE_P(Supply, CartIntegrationSupply, ::testing::Values(false, true),
	[](const auto & info) { return info.param ? std::string("Supply60") : std::string("Supply0"); });
TEST_F(CartIntegration, ForceArrowIgnoresHalfDefenseForElvesAndPushesUpToThreeHexes)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:enchantedQuiver", "core:grandElf", true));
	const auto * enemy = enemyStack();
	ASSERT_NE(enemy, nullptr);
	BattleAttackInfo shot(archer, enemy, 0, true);
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), shot), 5000);
	shot.secondaryAttack = true;
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), shot), 0);
	shot.secondaryAttack = false;
	shot.physicalDamage = false;
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), shot), 0);

	const auto * humanArcher = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(52), 10);
	ASSERT_NE(humanArcher, nullptr);
	BattleAttackInfo humanShot(humanArcher, enemy, 0, true);
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), humanShot), 0);

	const auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(40), 20);
	ASSERT_NE(target, nullptr);
	const auto openDest = newHorizonsCartEffects::forceArrowPushDestination(*battle(), *archer, *target);
	ASSERT_TRUE(openDest.has_value());
	EXPECT_EQ(BattleHex::getDistance(target->getPosition(), *openDest), 3);
	EXPECT_GT(BattleHex::getDistance(archer->getPosition(), *openDest),
		BattleHex::getDistance(archer->getPosition(), target->getPosition()));

	ASSERT_NE(addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(42), 10), nullptr);
	const auto shortDest = newHorizonsCartEffects::forceArrowPushDestination(*battle(), *archer, *target);
	ASSERT_TRUE(shortDest.has_value());
	EXPECT_EQ(*shortDest, BattleHex(41));
}
TEST_F(CartIntegration, HellforgeIgnitionFiresOnlyIfStackEndsNextActivationOnBurningHex)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:hellforge", "core:gog", true));
	const auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(75), 30);
	ASSERT_NE(target, nullptr);
	const auto targetId = target->unitId();

	const auto * nonGog = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(52), 10);
	ASSERT_NE(nonGog, nullptr);
	BattleAttackInfo nonGogShot(nonGog, target, 0, true);
	EXPECT_EQ(newHorizonsCartEffects::primaryHit(*battle(), nonGogShot, 100).hellforge, 0);

	BattleAttackInfo gogShot(archer, target, 0, true);
	const auto hit = newHorizonsCartEffects::primaryHit(*battle(), gogShot, 100);
	EXPECT_EQ(hit.hellforge, 24);
	EXPECT_EQ(hit.ignitionHex, BattleHex(75));
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), hit);
	EXPECT_EQ(battle()->battleGetUnitByID(targetId)->burningIgnitionHex(), BattleHex(75));

	const auto hpBefore = battle()->battleGetUnitByID(targetId)->getAvailableHealth();
	newHorizonsCartEffects::beginIgnitionActivation(*gameHandler, *battle(), *battle()->battleGetUnitByID(targetId), BattleUnitTurnReason::TURN_QUEUE);
	newHorizonsCartEffects::completeIgnitionActivation(*gameHandler, *battle(), *battle()->battleGetUnitByID(targetId), true);
	EXPECT_EQ(battle()->battleGetUnitByID(targetId)->getAvailableHealth(), hpBefore);
	EXPECT_EQ(battle()->battleGetUnitByID(targetId)->burningIgnitionHex(), BattleHex(75));

	newHorizonsCartEffects::completeIgnitionActivation(*gameHandler, *battle(), *battle()->battleGetUnitByID(targetId), false);
	EXPECT_LT(battle()->battleGetUnitByID(targetId)->getAvailableHealth(), hpBefore);
	EXPECT_FALSE(battle()->battleGetUnitByID(targetId)->burningIgnitionHex().isValid());

	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), hit);
	newHorizonsCartEffects::beginIgnitionActivation(*gameHandler, *battle(), *battle()->battleGetUnitByID(targetId), BattleUnitTurnReason::TURN_QUEUE);
	const auto hpMovedBefore = battle()->battleGetUnitByID(targetId)->getAvailableHealth();
	auto movedState = battle()->battleGetUnitByID(targetId)->acquireState();
	movedState->setPosition(BattleHex(76));
	BattleUnitsChanged movePack;
	movePack.battleID = battle()->getBattle()->getBattleID();
	UnitChanges upd(targetId, UnitChanges::EOperation::UPDATE);
	upd.data = movedState->save();
	movePack.changedStacks.push_back(std::move(upd));
	gameHandler->sendAndApply(movePack);
	newHorizonsCartEffects::completeIgnitionActivation(*gameHandler, *battle(), *battle()->battleGetUnitByID(targetId), false);
	EXPECT_EQ(battle()->battleGetUnitByID(targetId)->getAvailableHealth(), hpMovedBefore);
	EXPECT_FALSE(battle()->battleGetUnitByID(targetId)->burningIgnitionHex().isValid());
}
TEST_F(CartIntegration, ObeliskMedusaRangedGazeIgnoresDistanceAndUsesNoAmmo)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:obeliskOfMalassa", "core:medusa", true));
	const auto * farTarget = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(49), 20);
	ASSERT_NE(farTarget, nullptr);
	EXPECT_TRUE(newHorizonsCartEffects::obeliskRangedGaze(*battle(), archer));
	EXPECT_FALSE(battle()->battleHasDistancePenalty(archer, archer->getPosition(), farTarget->getPosition()));
	EXPECT_FALSE(archer->shots.isLimited());

	const auto * nonMedusa = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(52), 10);
	ASSERT_NE(nonMedusa, nullptr);
	EXPECT_FALSE(newHorizonsCartEffects::obeliskRangedGaze(*battle(), nonMedusa));
	BattleAttackInfo nonMedusaShot(nonMedusa, farTarget, 0, true);
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), nonMedusaShot), 0);
}
TEST_F(CartIntegration, CauldronPoisonAppliesOnlyToLizardmenAndWeakerApplicationPreservesSchedule)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:venomCauldron", "core:lizardman", true));
	const auto * enemy = enemyStack();
	ASSERT_NE(enemy, nullptr);
	const auto id = enemy->unitId();

	const auto * nonLizard = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(52), 10);
	ASSERT_NE(nonLizard, nullptr);
	BattleAttackInfo nonLizardShot(nonLizard, enemy, 0, true);
	EXPECT_EQ(newHorizonsCartEffects::primaryHit(*battle(), nonLizardShot, 100).poison, 0);

	BattleAttackInfo lizardShot(archer, enemy, 0, true);
	const auto hit = newHorizonsCartEffects::primaryHit(*battle(), lizardShot, 100);
	EXPECT_EQ(hit.poison, 8);
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), hit);
	auto poisoned = battle()->battleGetUnitByID(id)->acquireState();
	ASSERT_TRUE(poisoned->equipmentPoison);
	EXPECT_EQ(poisoned->physicalPoisonActivationsRemaining, 2);
	EXPECT_EQ(physicalPoison::tickDamage(poisoned.get()), 8);
	physicalPoison::advance(poisoned.get());
	EXPECT_EQ(physicalPoison::tickDamage(poisoned.get()), 8);
	physicalPoison::advance(poisoned.get());
	EXPECT_EQ(physicalPoison::tickDamage(poisoned.get()), 0);
	EXPECT_FALSE(poisoned->equipmentPoison);
	newHorizonsCartEffects::PrimaryHit weaker;
	weaker.source = archer->unitId();
	weaker.target = id;
	weaker.poison = 7;
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), weaker);
	EXPECT_EQ(battle()->battleGetUnitByID(id)->acquireState()->physicalPoisonBaseDamage, 8);
}

}
