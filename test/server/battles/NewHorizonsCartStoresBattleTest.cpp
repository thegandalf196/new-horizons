/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/entities/artifact/CartStores.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForServer.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"

namespace
{
class NewHorizonsCartStoresBattle : public HeroCommandFixture, public ::testing::WithParamInterface<int>
{
protected:
	ArtifactInstanceID attackerCart;
	ArtifactInstanceID defenderCart;

	void configurePlayer(PlayerSettings & settings) const override
	{
		BattleTestFixture::configurePlayer(settings);
		// One human answers the real accept/retry result query.
		if(settings.color == PlayerColor(1)) settings.connectedPlayerIDs.clear();
	}

	void prepare()
	{
		useRevisedOrders = true;
		ASSERT_NO_FATAL_FAILURE(startGame());
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:royalSupplyWagon")), ArtifactPosition::MACH2);
		giveArtifact(defenderSideHero, ArtifactID::AMMO_CART, ArtifactPosition::MACH2);
		attackerCart = newHorizonsCartStores::equippedCart(attackerSideHero)->getId();
		defenderCart = newHorizonsCartStores::equippedCart(defenderSideHero)->getId();
		gameHandler->battles->startBattle(attackerSideHero, defenderSideHero);
		ASSERT_EQ(gameState()->currentBattles.size(), 1u);
		for(int phase = 0; phase < 2; ++phase)
		{
			const auto & deployment = battle()->getDeploymentState();
			const auto side = deployment.independent ? deployment.activeSide()
				: (battle()->tacticDistance > 0 ? battle()->tacticsSide : BattleSide::NONE);
			if(side == BattleSide::NONE) break;
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(battle()->getBattleID(),
				battle()->sideToPlayer(side), BattleAction::makeEndOFTacticPhase(side)));
		}
	}

	int saved(ArtifactInstanceID id) const
	{
		const auto * cart = gameState()->getArtInstance(id);
		return cart ? cart->getSavedCartStores() : -100;
	}
};
}

TEST_P(NewHorizonsCartStoresBattle, AFinishedBattleUsesOneStoreForEachSideAndARetryUsesNone)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto oldId = battle()->getBattleID();
	EXPECT_EQ(newHorizonsCartStores::cartStores(attackerSideHero), 3);
	gameHandler->battles->cheatBattleVictory(PlayerColor(0));
	// The result is pending: the battle that may use the last Store keeps its benefit until it ends.
	EXPECT_EQ(saved(attackerCart), CArtifactInstance::FULL_CART_STORES);
	EXPECT_EQ(saved(defenderCart), CArtifactInstance::FULL_CART_STORES);
	const auto dialog = gameHandler->queries->topQuery(PlayerColor(0));
	ASSERT_NE(dialog, nullptr);
	ASSERT_EQ(dialog->getType(), QueryType::BattleDialog);
	QueryReply reply(dialog->queryID, GetParam());
	reply.player = PlayerColor(0);
	gameHandler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, reply);
	ASSERT_EQ(gameState()->getBattle(oldId), nullptr);
	if(GetParam() == 0)
	{
		EXPECT_EQ(saved(attackerCart), 2);
		EXPECT_EQ(saved(defenderCart), 2);
		EXPECT_EQ(newHorizonsCartStores::cartStores(attackerSideHero), 2);
	}
	else
	{
		ASSERT_NE(gameState()->getBattle(PlayerColor(0)), nullptr);
		EXPECT_EQ(saved(attackerCart), CArtifactInstance::FULL_CART_STORES);
		EXPECT_EQ(saved(defenderCart), CArtifactInstance::FULL_CART_STORES);
	}
}
INSTANTIATE_TEST_SUITE_P(AcceptAndRetry, NewHorizonsCartStoresBattle, ::testing::Values(0, 1));
