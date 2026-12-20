/*
 * NewHorizonsUnifiedActivationTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later; see license.txt file
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleMovementQuery.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsBattlecraft.h"
#include "../../../lib/battle/NewHorizonsBulwark.h"
#include "../../../lib/battle/NewHorizonsRampartSpecialties.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

class NewHorizonsUnifiedActivationTest : public HeroCommandFixture
{
protected:
	void activate(const battle::Unit * stack)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = stack->unitId();
		gameHandler->sendAndApply(active);
	}

	bool act(PlayerColor player, const BattleAction & action)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), player, action);
	}
};

TEST_F(NewHorizonsUnifiedActivationTest, MoveWithoutClosingActionAutoEndsInBasicDefendWithoutHoldingPerks)
{
	startGame();
	const auto bcId = SecondarySkill::decode("new-horizons:battlecraft");
	ASSERT_GE(bcId, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(bcId), 3, ChangeValueMode::ABSOLUTE);
	const auto armorerId = SecondarySkill::decode("new-horizons:armorer");
	ASSERT_GE(armorerId, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(armorerId), 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:armorer", "new-horizons:armorer.pavise"});

	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 50));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:archer"), 50));
	startBattle();
	beginCombat();

	const auto * pike = battle()->battleGetUnitsIf([](const battle::Unit * u)
	{
		return u && u->unitSide() == BattleSide::ATTACKER;
	}).front();
	const auto * archer = battle()->battleGetUnitsIf([](const battle::Unit * u)
	{
		return u && u->unitSide() == BattleSide::DEFENDER;
	}).front();
	ASSERT_NE(pike, nullptr);
	ASSERT_NE(archer, nullptr);

	const int baseDef = pike->getDefense(false);
	activate(pike);
	// Move 1 hex forward (nowhere near enemy -> no closing action other than Defend).
	const BattleHex dest(pike->getPosition().getX() + 1, pike->getPosition().getY());
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMove(pike, dest)));

	EXPECT_EQ(pike->getPosition(), dest);
	EXPECT_TRUE(pike->defended());
	EXPECT_FALSE(pike->holding());
	EXPECT_FALSE(pike->hasMovedThisActivation());
	EXPECT_GT(pike->getDefense(false), baseDef);
	// Holding-only perks (Battlecraft Defend, Pavise) must NOT fire on basic Defend after moving:
	// compare ranged damage taken while basic Defending vs while Holding.
	const auto dmgWhileBasicDefend = battle()->battleEstimateDamage(BattleAttackInfo(archer, pike, 0, true));

	// Now compare with Defending without moving (Holding):
	activate(pike);
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeDefend(pike)));
	EXPECT_TRUE(pike->defended());
	EXPECT_TRUE(pike->holding());
	const auto dmgWhileHolding = battle()->battleEstimateDamage(BattleAttackInfo(archer, pike, 0, true));
	EXPECT_LT(dmgWhileHolding.damage.max, dmgWhileBasicDefend.damage.min);
}

TEST_F(NewHorizonsUnifiedActivationTest, ShooterMoveStaysOpenForShootOrBasicDefendAndForbidsWaitOrSecondMove)
{
	startGame();
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:archer"), 40));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 100));
	startBattle();
	beginCombat();

	const auto * archer = battle()->battleGetUnitsIf([](const battle::Unit * u)
	{
		return u && u->unitSide() == BattleSide::ATTACKER;
	}).front();
	const auto * enemy = battle()->battleGetUnitsIf([](const battle::Unit * u)
	{
		return u && u->unitSide() == BattleSide::DEFENDER;
	}).front();
	ASSERT_NE(archer, nullptr);
	ASSERT_NE(enemy, nullptr);

	// Place enemy within Archer's Range 7 so the shooter has a legal target after moving.
	BattleStackMoved placeEnemy;
	placeEnemy.battleID = BattleID(0);
	placeEnemy.stack = enemy->unitId();
	placeEnemy.tilesToMove = {BattleHex(7, 5)};
	placeEnemy.teleporting = true;
	gameHandler->sendAndApply(placeEnemy);

	activate(archer);
	const BattleHex step(archer->getPosition().getX() + 1, archer->getPosition().getY());
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMove(archer, step)));
	// Shooter still has a legal target from `step` -> turn stays open!
	EXPECT_EQ(archer->getPosition(), step);
	EXPECT_TRUE(archer->hasMovedThisActivation());
	EXPECT_FALSE(archer->defended());
	EXPECT_EQ(battle()->battleActiveUnit(), archer);
	// The command surface keeps stationary melee while retiring the movement
	// allowance. Physical reach stays available to hypothetical future turns.
	const auto actionHexes = battle::availableMovementActionHexes(*battle(), *archer);
	ASSERT_EQ(actionHexes.size(), 1u);
	EXPECT_TRUE(actionHexes.contains(step));
	EXPECT_GT(battle()->battleGetAvailableHexes(archer, false).size(), actionHexes.size());
	const BattleHex adjacent(step.getX() + 1, step.getY());
	const BattleHex distant(step.getX() + 3, step.getY());
	EXPECT_TRUE(battle()->battleCanAttackHex(actionHexes, archer, adjacent));
	EXPECT_FALSE(battle()->battleCanAttackHex(actionHexes, archer, distant));
	EXPECT_FALSE(battle()->toWhichHexMove(actionHexes, archer, adjacent).isValid());

	// Wait and second Walk are forbidden after moving.
	EXPECT_FALSE(act(PlayerColor(0), BattleAction::makeWait(archer)));
	const BattleHex step2(step.getX() + 1, step.getY());
	EXPECT_FALSE(act(PlayerColor(0), BattleAction::makeMove(archer, step2)));
	EXPECT_EQ(archer->getPosition(), step);

	// Shooting closes the activation and clears movedThisActivation.
	const auto enemyHpBefore = enemy->getAvailableHealth();
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeShotAttack(archer, enemy)));
	EXPECT_LT(enemy->getAvailableHealth(), enemyHpBefore);
	EXPECT_FALSE(archer->hasMovedThisActivation());
	EXPECT_FALSE(archer->defended());
	EXPECT_FALSE(archer->holding());

	// On the next activation, moving and then clicking Defend applies basic Defend (not Holding).
	activate(archer);
	const BattleHex back(step.getX() - 1, step.getY());
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMove(archer, back)));
	ASSERT_TRUE(archer->hasMovedThisActivation());
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeDefend(archer)));
	EXPECT_FALSE(archer->hasMovedThisActivation());
	EXPECT_TRUE(archer->defended());
	EXPECT_FALSE(archer->holding());
}

TEST_F(NewHorizonsUnifiedActivationTest, PlasmaMoveKeepsCastingWithoutAnotherMovementAllowance)
{
	startGame();
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	const auto plasmaType = creatureByName("core:energyElemental");
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), plasmaType, 25));
	// Protection from Fire needs an ally to target; alone, the move would close the activation.
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 10));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 100));
	startBattle();
	beginCombat();
	const auto * plasma = battle()->battleGetUnitsIf([plasmaType](const battle::Unit * unit)
	{
		return unit && unit->unitSide() == BattleSide::ATTACKER && unit->creatureId() == plasmaType;
	}).front();
	activate(plasma);
	const auto physicalDestinations = battle()->battleGetAvailableHexes(plasma, false);
	BattleHex destination = plasma->getPosition();
	for(const auto candidate : physicalDestinations)
		if(BattleHex::getDistance(plasma->getPosition(), candidate) > BattleHex::getDistance(plasma->getPosition(), destination))
			destination = candidate;
	ASSERT_EQ(BattleHex::getDistance(plasma->getPosition(), destination), plasma->getMovementRange(0));
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMove(plasma, destination)));
	ASSERT_TRUE(plasma->hasMovedThisActivation());
	EXPECT_EQ(battle()->battleActiveUnit(), plasma);
	EXPECT_TRUE(plasma->canCast());
	const auto available = battle::availableMovementActionHexes(*battle(), *plasma);
	ASSERT_EQ(available.size(), 1u);
	EXPECT_TRUE(available.contains(destination));
	BattleHex secondMove;
	for(const auto candidate : battle()->battleGetAvailableHexes(plasma, false))
		if(candidate != destination)
		{
			secondMove = candidate;
			break;
		}
	ASSERT_TRUE(secondMove.isAvailable());
	EXPECT_FALSE(battle()->toWhichHexMove(available, plasma, secondMove).isValid());
	EXPECT_FALSE(act(PlayerColor(0), BattleAction::makeMove(plasma, secondMove)));
	const auto * enemy = battle()->battleGetUnitsIf([](const battle::Unit * unit)
	{
		return unit && unit->unitSide() == BattleSide::DEFENDER;
	}).front();
	EXPECT_FALSE(act(PlayerColor(0), BattleAction::makeMeleeAttack(plasma, enemy->getPosition(), secondMove)));
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeDefend(plasma)));
	EXPECT_TRUE(plasma->defended());
	EXPECT_FALSE(plasma->holding());
}

TEST_F(NewHorizonsUnifiedActivationTest, BrittleUnitMovesWithNoStanceAndStripsHolding)
{
	startGame();
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 50));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 50));
	startBattle();
	beginCombat();

	const auto * pike = battle()->battleGetUnitsIf([](const battle::Unit * u)
	{
		return u && u->unitSide() == BattleSide::ATTACKER;
	}).front();
	ASSERT_NE(pike, nullptr);

	activate(pike);
	// Apply Brittle marker during the active turn (after activation start).
	Bonus brittle(BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, BonusType::NONE, BonusSource::HERO_SPECIAL, 100,
		BonusSourceID(defenderSideHero->getHeroTypeID()));
	brittle.stacking = newHorizonsRampart::BRITTLE_STACKING;
	SetStackEffect sse;
	sse.battleID = BattleID(0);
	sse.toAdd.emplace_back(pike->unitId(), std::vector<Bonus>{brittle});
	gameHandler->sendAndApply(sse);
	ASSERT_GT(newHorizonsRampart::brittlePermille(*pike), 0);

	const BattleHex dest(pike->getPosition().getX() + 1, pike->getPosition().getY());
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMove(pike, dest)));
	EXPECT_EQ(pike->getPosition(), dest);
	EXPECT_FALSE(pike->defended());
	EXPECT_FALSE(pike->holding());
}

TEST_F(NewHorizonsUnifiedActivationTest, StackSerializationRoundTripsHoldingAt1210AndLoads1209)
{
	startGame();
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 20));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 20));
	startBattle();
	beginCombat();

	const auto * pike = battle()->battleGetStackByID(
		battle()->battleGetUnitsIf([](const battle::Unit * u) { return u && u->unitSide() == BattleSide::ATTACKER; }).front()->unitId());
	ASSERT_NE(pike, nullptr);
	activate(pike);
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeDefend(pike)));
	ASSERT_TRUE(pike->defended());
	ASSERT_TRUE(pike->holding());

	// 1210 round-trip preserves Holding (movedDefendStance == false).
	CMemorySerializer wire;
	wire.oser & *pike;
	CStack loaded;
	wire.iser & loaded;
	EXPECT_TRUE(loaded.defending);
	EXPECT_FALSE(loaded.movedDefendStance);
	EXPECT_TRUE(loaded.holding());
	EXPECT_FALSE(loaded.movedThisActivation);

	// 1209 compatibility: loading a 1209 stack with defending=true restores Holding.
	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::NEW_HORIZONS_RESISTANCE_RULES;
	legacy.iser.version = ESerializationVersion::NEW_HORIZONS_RESISTANCE_RULES;
	legacy.oser & *pike;
	CStack loaded1209;
	legacy.iser & loaded1209;
	EXPECT_TRUE(loaded1209.defending);
	EXPECT_FALSE(loaded1209.movedDefendStance);
	EXPECT_TRUE(loaded1209.holding());
	EXPECT_FALSE(loaded1209.movedThisActivation);

	// Validation: movedDefendStance without defended() is rejected.
	CStack invalid;
	invalid.defending = false;
	invalid.movedDefendStance = true;
	CMemorySerializer badWire;
	EXPECT_THROW(badWire.oser & invalid, std::runtime_error);
}

TEST_F(NewHorizonsUnifiedActivationTest, MoveThenAdjacentKillGrantsPursuitWithoutSoftLock)
{
	startGame();
	const auto offenseId = SecondarySkill::decode("new-horizons:offense");
	ASSERT_GE(offenseId, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(offenseId), 1, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:offense", "new-horizons:offense.pursuit"});

	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:crusader"), 50));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:pikeman"), 1));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 50));
	startBattle();
	beginCombat();

	auto * crusader = battle()->battleGetStackByID(
		battle()->battleGetUnitsIf([](const battle::Unit * u) { return u && u->unitSide() == BattleSide::ATTACKER; }).front()->unitId());
	auto * fragile = battle()->battleGetStackByID(
		battle()->battleGetUnitsIf([](const battle::Unit * u) { return u && u->unitSide() == BattleSide::DEFENDER && u->getCount() == 1; }).front()->unitId());
	ASSERT_NE(crusader, nullptr);
	ASSERT_NE(fragile, nullptr);

	// Place Crusader 2 hexes away from fragile enemy so it can WALK adjacent, then attack from there.
	BattleStackMoved move;
	move.battleID = BattleID(0);
	move.stack = crusader->unitId();
	move.tilesToMove = {BattleHex(fragile->getPosition().getX() - 2, fragile->getPosition().getY())};
	move.teleporting = true;
	gameHandler->sendAndApply(move);

	activate(crusader);
	const BattleHex adj(fragile->getPosition().getX() - 1, fragile->getPosition().getY());
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMove(crusader, adj)));
	ASSERT_TRUE(crusader->hasMovedThisActivation());

	// Attack fragile enemy from `adj` -> kills it -> Pursuit continuation opens with movedThisActivation cleared.
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMeleeAttack(crusader, fragile->getPosition(), adj)));
	EXPECT_FALSE(fragile->alive());
	EXPECT_FALSE(crusader->hasMovedThisActivation());
	EXPECT_GT(crusader->pursuitMovementRemaining, 0);
	EXPECT_GT(battle::availableMovementActionHexes(*battle(), *crusader).size(), 1u);
	// Pursuit walk must succeed (not rejected as a second move!) and must not grant Defend.
	const BattleHex pursuitHex(adj.getX() - 1, adj.getY());
	ASSERT_TRUE(act(PlayerColor(0), BattleAction::makeMove(crusader, pursuitHex)));
	EXPECT_EQ(crusader->getPosition(), pursuitHex);
	EXPECT_FALSE(crusader->defended());
}

