/*
 * NewHorizonsSecretTunnelTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "BattleTestFixture.h"

#include "../../../lib/CStack.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleHex.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/NewHorizonsSecretTunnel.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/entities/building/TownFortifications.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/ObstacleCasterProxy.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

namespace
{
// Row 9 of the siege field, far from the gate: the indestructible wall stands
// at hex 165 and the moat at 164. Walking out through the gate takes 10 hexes.
const BattleHex tunnelHome(13, 9);
const BattleHex tunnelWall(12, 9);
const BattleHex tunnelMoat(11, 9);
const BattleHex tunnelSortieHex(10, 9);
const BattleHex tunnelEnemyHex(9, 9);

class NewHorizonsSecretTunnelTest : public BattleTestFixture
{
protected:
	CGTownInstance * town = nullptr;

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void startSiege(bool tunnel)
	{
		startGame(true);
		const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
		ASSERT_EQ(towns.size(), 1u);
		town = towns.front();
		// The Citadel digs the moat that a sortie passes beneath.
		ASSERT_TRUE(gameHandler->buildStructure(town->id, BuildingID::CITADEL, true));
		if(tunnel)
			town->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::SIEGE_SORTIE,
				BonusSource::OTHER, 0, BonusSourceID()));
		startBattle(town);

		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!remove.changedStacks.empty())
			gameHandler->sendAndApply(remove);

		// The fixture skips the flow processor's moat placement; cast it the same way.
		const auto & fortifications = town->fortificationsLevel();
		ASSERT_TRUE(fortifications.hasMoat);
		auto caster = spells::SilentCaster(PlayerColor(1), nullptr);
		auto cast = spells::BattleCast(battle(), &caster, spells::Mode::PASSIVE, fortifications.moatSpell.toSpell());
		cast.cast(gameHandler->spellcastEnvironment(), spells::Target());
		ASSERT_TRUE(std::ranges::any_of(battle()->battleGetAllObstaclesOnPos(tunnelMoat, false), [](const auto & obstacle)
		{
			return obstacle->obstacleType == CObstacleInstance::MOAT;
		}));
	}

	void activate(const CStack * stack)
	{
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = stack->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
	}

	bool sortie(const CStack * stack, const BattleHex & target, const BattleHex & from)
	{
		activate(stack);
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(stack->unitSide()),
			BattleAction::makeMeleeAttack(stack, target, from, false));
	}
};
}

TEST_F(NewHorizonsSecretTunnelTest, DefenderSortiesUnderWallAndMoatTakesRetaliationAndReturnsHome)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(true));
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), tunnelHome, 20);
	auto * enemy = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), tunnelEnemyHex, 40);
	ASSERT_NE(defender, nullptr);
	ASSERT_NE(enemy, nullptr);
	beginCombat();

	ASSERT_TRUE(newHorizonsSecretTunnel::canSortie(*battle(), *defender));
	ASSERT_GE(defender->getMovementRange(0), 3);
	ASSERT_LT(defender->getMovementRange(0), 8);
	const auto sources = newHorizonsSecretTunnel::sortieSources(*battle(), *defender);
	EXPECT_TRUE(sources.contains(tunnelSortieHex));
	EXPECT_FALSE(sources.contains(tunnelMoat)) << "A sortie never strikes from the tunnelMoat";
	EXPECT_FALSE(sources.contains(tunnelWall));
	EXPECT_EQ(newHorizonsSecretTunnel::sortieDistance(*battle(), *defender, tunnelSortieHex), 3);
	EXPECT_FALSE(battle()->battleGetAvailableHexes(defender, false).contains(tunnelSortieHex))
		<< "Only the sortie, not ordinary movement, passes the wall";
	EXPECT_TRUE(battle()->battleCanAttackHex(
		newHorizonsSecretTunnel::meleeSources(*battle(), *defender, battle()->battleGetAvailableHexes(defender, false)),
		defender, tunnelEnemyHex));

	const auto defenderHealth = defender->getAvailableHealth();
	const auto enemyHealth = enemy->getAvailableHealth();
	ASSERT_TRUE(sortie(defender, tunnelEnemyHex, tunnelSortieHex));
	EXPECT_EQ(defender->getPosition(), tunnelHome);
	EXPECT_LT(enemy->getAvailableHealth(), enemyHealth);
	EXPECT_LT(defender->getAvailableHealth(), defenderHealth) << "The struck stack retaliates normally";
	EXPECT_TRUE(enemy->alive());
}

TEST_F(NewHorizonsSecretTunnelTest, OrdinaryMovementAndOutOfRangeTargetsNeverUseTheTunnel)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(true));
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), tunnelHome, 20);
	const BattleHex farEnemy(4, 9);
	auto * enemy = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), farEnemy, 40);
	ASSERT_NE(enemy, nullptr);
	beginCombat();

	activate(defender);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
		BattleAction::makeMove(defender, tunnelSortieHex)));
	EXPECT_EQ(defender->getPosition(), tunnelHome);

	const BattleHex farSource(5, 9);
	EXPECT_FALSE(newHorizonsSecretTunnel::sortieDistance(*battle(), *defender, farSource).has_value());
	EXPECT_FALSE(sortie(defender, farEnemy, farSource));
	EXPECT_EQ(defender->getPosition(), tunnelHome);
}

TEST_F(NewHorizonsSecretTunnelTest, ServerRejectsSortieThatCannotStrikeBeforeTheStackLeaves)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(true));
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), tunnelHome, 20);
	auto * enemy = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), tunnelEnemyHex, 40);
	ASSERT_NE(enemy, nullptr);
	beginCombat();

	const BattleHex detached(9, 7);
	ASSERT_TRUE(newHorizonsSecretTunnel::sortieDistance(*battle(), *defender, detached).has_value());
	ASSERT_FALSE(battle()->isMeleeAttackPossible(defender, enemy, detached));
	const auto enemyHealth = enemy->getAvailableHealth();
	EXPECT_FALSE(sortie(defender, tunnelEnemyHex, detached));
	EXPECT_EQ(defender->getPosition(), tunnelHome);
	EXPECT_EQ(enemy->getAvailableHealth(), enemyHealth);
}

TEST_F(NewHorizonsSecretTunnelTest, NoSortieWithoutTheBuilding)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(false));
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), tunnelHome, 20);
	auto * enemy = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), tunnelEnemyHex, 40);
	ASSERT_NE(enemy, nullptr);
	beginCombat();

	EXPECT_FALSE(newHorizonsSecretTunnel::canSortie(*battle(), *defender));
	EXPECT_TRUE(newHorizonsSecretTunnel::sortieSources(*battle(), *defender).empty());
	EXPECT_FALSE(sortie(defender, tunnelEnemyHex, tunnelSortieHex));
	EXPECT_EQ(defender->getPosition(), tunnelHome);
}

TEST_F(NewHorizonsSecretTunnelTest, AttackersCannotUseTheTunnel)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(true));
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), tunnelSortieHex, 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), tunnelHome, 40);
	ASSERT_NE(defender, nullptr);
	beginCombat();

	EXPECT_FALSE(newHorizonsSecretTunnel::hasTunnelAccess(*battle(), *attacker));
	EXPECT_TRUE(newHorizonsSecretTunnel::sortieSources(*battle(), *attacker).empty());
	EXPECT_FALSE(sortie(attacker, tunnelHome, BattleHex(14, 9)));
	EXPECT_EQ(attacker->getPosition(), tunnelSortieHex);
}

TEST_F(NewHorizonsSecretTunnelTest, ShootersCannotSortie)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(true));
	auto * archer = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), tunnelHome, 20);
	auto * enemy = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), tunnelEnemyHex, 40);
	ASSERT_NE(enemy, nullptr);
	beginCombat();

	ASSERT_TRUE(archer->isShooter());
	EXPECT_FALSE(newHorizonsSecretTunnel::hasTunnelAccess(*battle(), *archer));
	EXPECT_FALSE(sortie(archer, tunnelEnemyHex, tunnelSortieHex));
	EXPECT_EQ(archer->getPosition(), tunnelHome);
}

TEST_F(NewHorizonsSecretTunnelTest, ASortieIsNotForecast)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(true));
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), tunnelHome, 20);
	auto * enemy = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), tunnelEnemyHex, 40);
	ASSERT_TRUE(defender && enemy);
	beginCombat();
	activate(defender);
	// The way out runs beneath the wall and the moat and back, which the forecast does not follow.
	EXPECT_EQ(battle::engagement::meleeEngagement(*battle(), *defender, *enemy, {tunnelSortieHex, 3}).unsupported,
		"a Secret Tunnel sortie");
}

TEST_F(NewHorizonsSecretTunnelTest, AWalkThroughTheGateIsNotForecast)
{
	ASSERT_NO_FATAL_FAILURE(startSiege(false));
	// A defender walking out opens the gate as it passes.
	auto * walker = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(BattleHex::GATE_INNER + 2), 20);
	auto * outside = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(BattleHex::GATE_BRIDGE - 2), 40);
	ASSERT_TRUE(walker && outside);
	beginCombat();
	activate(walker);
	const BattleHex from(BattleHex::GATE_BRIDGE - 1);
	const int distance = static_cast<int>(battle()->battleGetDistances(walker, walker->getPosition())[from.toInt()]);
	ASSERT_GT(distance, 0);
	EXPECT_EQ(battle::engagement::meleeEngagement(*battle(), *walker, *outside, {from, distance}).unsupported,
		"a path through the gate");
}
