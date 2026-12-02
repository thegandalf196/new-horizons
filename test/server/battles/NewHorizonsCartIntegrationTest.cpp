/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../server/ServerSpellCastEnvironment.h"
#include "../../../lib/battle/NewHorizonsCartEffects.h"
#include "../../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../../lib/battle/CartReliquary.h"
#include "../../../lib/battle/NewHorizonsBulwark.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/ProjectedUnitEnvironmentState.h"
#include "../../../lib/spells/CartSpellRefund.h"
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
	void prepare(const char * artifact, const char * creature = "core:archer", bool enemyReliquary = false)
	{
		startGame();
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:warMachines")),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		// Cart benefits scale with Supply: Expert Quartermaster gives 60.
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), ArtifactPosition::MACH2);
		attackerSideHero->clearSlots();
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName(creature), 20));
		if(enemyReliquary)
		{
			giveArtifact(defenderSideHero, ArtifactID(ArtifactID::decode("new-horizons:soulReliquary")), ArtifactPosition::MACH2);
			defenderSideHero->clearSlots();
			ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:boneDragon"), 10));
			ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:skeleton"), 20));
		}
		startBattle();
		for(const auto & unit : battle()->stacks)
			if(unit->unitSide() == BattleSide::ATTACKER && unit->creatureId() == creatureByName(creature))
				archer = unit.get();
		ASSERT_NE(archer, nullptr);
		ASSERT_EQ(newHorizonsCartEffects::cartScaling(attackerSideHero), 60);
	}
	void nextRound()
	{
		BattleNextRound next;
		next.battleID = battle()->getBattleID();
		gameState()->apply(next);
	}
};
TEST_F(CartIntegration, EquippedPrismHasNoStackAndAppliesFractionalSharedProtection)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:elementalPrism"));
	EXPECT_EQ(newHorizonsEquipment::manufacture(attackerSideHero, ArtifactPosition::MACH2), FactionID::CONFLUX);
	EXPECT_EQ(archer->cartPassives().magicalReductionBasisPoints, 1600);
	EXPECT_EQ(archer->cartPassives().initiative, 0);
	for(const auto & unit : battle()->stacks)
		EXPECT_FALSE(unit->isAmmoCart());
	const auto snapshot = battle::ProjectedUnitEnvironmentState::capture(*battle());
	EXPECT_EQ(snapshot.inputs(BattleSide::ATTACKER).cart.faction, FactionID::CONFLUX);
	EXPECT_EQ(snapshot.inputs(BattleSide::ATTACKER).cart.siege, 60);
}
TEST_F(CartIntegration, DrumAddsFlatInitiativeOnlyInRoundOne)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:musterDrum"));
	while(battle()->getRound() < 1) nextRound();
	EXPECT_EQ(archer->cartPassives().initiative, 2);
	const auto opening = archer->getInitiative();
	nextRound();
	EXPECT_EQ(archer->cartPassives().initiative, 0);
	EXPECT_EQ(archer->getInitiative(), opening - 2);
}
TEST_F(CartIntegration, QuiverHasOneSideAllowanceAndRefreshesNextRound)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:enchantedQuiver"));
	while(battle()->getRound() < 1) nextRound();
	EXPECT_EQ(newHorizonsCartEffects::shotLuck(*battle(), archer, true), 2);
	EXPECT_EQ(newHorizonsCartEffects::shotLuck(*battle(), archer, false), 0);
	BattleCartEffectStateChanged consumed;
	consumed.battleID = battle()->getBattleID();
	consumed.side = BattleSide::ATTACKER;
	consumed.state.quiverRound = battle()->getRound();
	gameState()->apply(consumed);
	EXPECT_EQ(newHorizonsCartEffects::shotLuck(*battle(), archer, true), 0);
	nextRound();
	EXPECT_EQ(newHorizonsCartEffects::shotLuck(*battle(), archer, true), 2);
}
TEST_F(CartIntegration, CapacitorRefundsHalfNetPaymentAndKeepsBufferProvenance)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:arcaneCapacitor"));
	while(battle()->getRound() < 1) nextRound();
	attackerSideHero->initializeSpellPoints(0, 10);
	attackerSideHero->spendMana(gameHandler->spellEnv.get(), 4);
	newHorizonsCartEffects::refundPaidSpell(*gameHandler->spellEnv, *battle(), *attackerSideHero,
		BattleSide::ATTACKER, 4, 0, 10, 0, 10);
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), 0);
	EXPECT_EQ(attackerSideHero->getBufferSpellPoints(), 8);
	attackerSideHero->spendMana(gameHandler->spellEnv.get(), 2);
	newHorizonsCartEffects::refundPaidSpell(*gameHandler->spellEnv, *battle(), *attackerSideHero,
		BattleSide::ATTACKER, 2, 0, 8, 0, 8);
	EXPECT_EQ(attackerSideHero->getBufferSpellPoints(), 6);
}
TEST_F(CartIntegration, ObeliskUsesOnlyPrimaryPhysicalShots)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:obeliskOfMalassa"));
	const auto * enemy = battle()->battleGetFightingHero(BattleSide::DEFENDER);
	ASSERT_NE(enemy, nullptr);
	BattleAttackInfo shot(archer, archer, 0, true);
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), shot), 3000);
	shot.secondaryAttack = true;
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), shot), 0);
	shot.secondaryAttack = false;
	shot.physicalDamage = false;
	EXPECT_EQ(newHorizonsCartEffects::rangedPenetration(*battle(), shot), 0);
}
TEST_F(CartIntegration, ReliquaryRestoresOnlyTemporaryCasualtiesAndCountsEachEnemyOnce)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:soulReliquary", "core:skeleton"));
	auto patient = archer->acquireState();
	int64_t ownLoss = archer->getMaxHealth() * 10;
	patient->damage(ownLoss);
	battle()->updateUnit(archer->unitId(), patient->save(), -ownLoss);
	const auto survivorCount = archer->getCount();
	const battle::Unit * enemy = nullptr;
	for(const auto * unit : battle()->battleAliveUnits())
		if(unit->unitSide() == BattleSide::DEFENDER && !unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
		{
			enemy = unit;
			break;
		}
	ASSERT_NE(enemy, nullptr);
	ASSERT_GT(enemy->getBattleStartMaximumAggregateHP(), 0);
	const auto deadID = enemy->unitId();
	auto dead = enemy->acquireState();
	int64_t lethal = dead->getAvailableHealth();
	dead->damage(lethal);
	battle()->updateUnit(deadID, dead->save(), -lethal);
	newHorizonsCartEffects::resolveDestroyed(*battle(), *battle(), {deadID});
	EXPECT_TRUE(battle()->getCartEffectState(BattleSide::ATTACKER).harvestedUnits.contains(deadID));
	EXPECT_GT(archer->getCount(), survivorCount);
	EXPECT_GT(archer->getHealth().getResurrected(), 0);
	const auto restored = archer->getAvailableHealth();
	newHorizonsCartEffects::resolveDestroyed(*battle(), *battle(), {deadID});
	EXPECT_EQ(archer->getAvailableHealth(), restored);
}
TEST_F(CartIntegration, CauldronPoisonIsTwoFlatTicksAndWeakerApplicationPreservesSchedule)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:venomCauldron"));
	const battle::Unit * enemy = nullptr;
	for(const auto * unit : battle()->battleAliveUnits())
		if(unit->unitSide() == BattleSide::DEFENDER && !unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
		{
			enemy = unit;
			break;
		}
	ASSERT_NE(enemy, nullptr);
	const auto id = enemy->unitId();
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), {archer->unitId(), id, 0, 8});
	auto poisoned = battle()->battleGetUnitByID(id)->acquireState();
	ASSERT_TRUE(poisoned->equipmentPoison);
	EXPECT_EQ(poisoned->physicalPoisonActivationsRemaining, 2);
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(poisoned.get()), 8);
	newHorizonsBulwark::advancePhysicalPoison(poisoned.get());
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(poisoned.get()), 8);
	newHorizonsBulwark::advancePhysicalPoison(poisoned.get());
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(poisoned.get()), 0);
	EXPECT_FALSE(poisoned->equipmentPoison);
	newHorizonsCartEffects::applyPrimary(*gameHandler, *battle(), {archer->unitId(), id, 0, 7});
	EXPECT_EQ(battle()->battleGetUnitByID(id)->acquireState()->physicalPoisonBaseDamage, 8);
}

TEST_F(CartIntegration, CompoundAttackDefersReliquaryUntilAllItsDeathsAreCommitted)
{
	ASSERT_NO_FATAL_FAILURE(prepare("new-horizons:arcaneCapacitor", "core:archer", true));
	const battle::Unit * dyingDragon = nullptr;
	const battle::Unit * survivingSkeletons = nullptr;
	for(const auto * unit : battle()->battleAliveUnits())
		if(unit->unitSide() == BattleSide::DEFENDER)
		{
			if(unit->creatureId() == creatureByName("core:boneDragon")) dyingDragon = unit;
			if(unit->creatureId() == creatureByName("core:skeleton")) survivingSkeletons = unit;
		}
	ASSERT_NE(dyingDragon, nullptr);
	ASSERT_NE(survivingSkeletons, nullptr);
	const auto injure = [this](const battle::Unit & unit, int creatures)
	{
		auto state = unit.acquireState();
		int64_t lost = static_cast<int64_t>(unit.getMaxHealth()) * creatures;
		state->damage(lost);
		battle()->updateUnit(unit.unitId(), state->save(), -lost);
	};
	injure(*dyingDragon, 9);
	injure(*survivingSkeletons, 10);
	const auto skeletonCount = survivingSkeletons->getCount();
	auto reflectedAttacker = archer->acquireState();
	int64_t reflected = reflectedAttacker->getAvailableHealth();
	reflectedAttacker->damage(reflected);
	BattleAttack packet;
	packet.battleID = battle()->getBattleID();
	packet.stackAttacking = archer->unitId();
	packet.attackerChanges.battleID = packet.battleID;
	UnitChanges attackerUpdate(archer->unitId(), UnitChanges::EOperation::UPDATE);
	attackerUpdate.data = reflectedAttacker->save();
	attackerUpdate.healthDelta = -reflected;
	packet.attackerChanges.changedStacks.push_back(std::move(attackerUpdate));
	BattleStackAttacked victim;
	victim.attackerID = archer->unitId();
	victim.stackAttacked = dyingDragon->unitId();
	victim.damageAmount = dyingDragon->getAvailableHealth();
	auto killedDragon = dyingDragon->acquireState();
	CStack::prepareAttacked(victim, gameHandler->getRandomGenerator(), killedDragon, false, false);
	packet.bsa.push_back(std::move(victim));
	ASSERT_NO_THROW(gameState()->apply(packet));
	EXPECT_FALSE(dyingDragon->alive());
	EXPECT_GT(survivingSkeletons->getCount(), skeletonCount);
	EXPECT_GT(survivingSkeletons->acquireState()->getHealth().getResurrected(), 0);
	EXPECT_TRUE(battle()->getCartEffectState(BattleSide::DEFENDER).harvestedUnits.contains(archer->unitId()));
}

}
