/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../server/battles/HeroCommandFixture.h"
#include "../../AI/HorizonsBattleAI/SiegeTactics.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/ReachabilityInfo.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/mapObjects/CGTownInstance.h"

namespace
{
class Quiet final : public CBattleCallback
{
public:
	Quiet() : CBattleCallback(PlayerColor(0), nullptr) {}
};
}

class HorizonsBattleAISiegeTest : public HeroCommandFixture
{
protected:
	std::shared_ptr<Quiet> callback;

	void besiege()
	{
		useCommands = false;
		startGame(true);
		const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
		ASSERT_EQ(towns.size(), 1u);
		ASSERT_NO_FATAL_FAILURE(startBattle(towns.front()));
	}

	std::shared_ptr<CPlayerBattleCallback> view()
	{
		callback = std::make_shared<Quiet>();
		callback->onBattleStarted(battle());
		return callback->getBattle(BattleID(0));
	}

	std::optional<BattleAction> advance(const CStack & actor)
	{
		const auto seen = view();
		const auto reach = seen->getReachability(&actor);
		return horizonsCombat::closeUpToTheWalls(*seen, actor, reach, seen->battleGetAvailableHexes(reach, &actor, false));
	}
};

/// With the gate shut a walker has no way to anyone; it must not stand in front of the towers.
TEST_F(HorizonsBattleAISiegeTest, infantryClosesUpToAShutGate)
{
	ASSERT_NO_FATAL_FAILURE(besiege());
	const BattleHex start(1, 5);
	const auto * walker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), start, 20);
	addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(15, 5), 20);
	beginCombat();
	const auto action = advance(*walker);
	ASSERT_TRUE(action);
	EXPECT_EQ(action->actionType, EActionType::WALK);
	const auto gate = battle()->wallPartToBattleHex(EWallPart::GATE);
	const auto end = action->target.front().hexValue;
	EXPECT_LT(BattleHex::getDistance(end, gate), BattleHex::getDistance(start, gate));
	EXPECT_FALSE(battle()->battleIsInsideWalls(end));
}

TEST_F(HorizonsBattleAISiegeTest, anEnemyOutsideTheWallsIsMetInTheOrdinaryWay)
{
	ASSERT_NO_FATAL_FAILURE(besiege());
	const auto * walker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(1, 5), 20);
	addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(7, 5), 20);
	beginCombat();
	EXPECT_FALSE(advance(*walker));
}

TEST_F(HorizonsBattleAISiegeTest, theDefenderKeepsItsPlace)
{
	ASSERT_NO_FATAL_FAILURE(besiege());
	addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(1, 5), 20);
	const auto * guard = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(15, 5), 20);
	beginCombat();
	EXPECT_FALSE(advance(*guard));
}
