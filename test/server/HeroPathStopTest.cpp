/*
 * HeroPathStopTest.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"

#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"

#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../server/CGameHandler.h"

namespace heroPathStopTest
{

namespace
{
const PlayerColor WALKER(0);
const PlayerColor ENEMY(1);

class ReceiptServer final : public GameHandlerTestServer
{
public:
	std::optional<bool> accepted;
	int steps = 0;
	int battles = 0;

	explicit ReceiptServer(std::shared_ptr<CGameState> state)
		: GameHandlerTestServer(std::move(state), WALKER) {}

	void applyPack(CPackForClient & pack) override
	{
		note(pack);
		GameHandlerTestServer::applyPack(pack);
	}

	void sendPack(CPackForClient & pack, GameConnectionID connection) override
	{
		note(pack);
		GameHandlerTestServer::sendPack(pack, connection);
	}

private:
	void note(const CPackForClient & pack)
	{
		if(const auto * receipt = dynamic_cast<const PackageApplied *>(&pack))
			accepted = receipt->result;
		if(dynamic_cast<const TryMoveHero *>(&pack))
			++steps;
		if(dynamic_cast<const BattleStart *>(&pack))
			++battles;
	}
};
}

/// A player sends a hero's whole way at once. What the player could not see may stop the hero on it.
class HeroPathStopTest : public TinyMapGameTest
{
protected:
	const int3 start{10, 10, 0};
	CGHeroInstance * hero = nullptr;
	std::unique_ptr<ReceiptServer> server;
	std::unique_ptr<CGameHandler> handler;

	TinyH3M::TinyH3MBuilder field()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(WALKER).playerActive(ENEMY)
			.hero(start, HeroTypeID(0), WALKER).heroGarrison({{CreatureID(0), 50}})
			.hero({30, 30, 0}, HeroTypeID(2), ENEMY).heroGarrison({{CreatureID(0), 1}});
		return builder;
	}

	void begin(TinyH3M::TinyH3MBuilder builder)
	{
		startWithMap(std::move(builder));
		hero = findHeroByOwner(WALKER);
		ASSERT_NE(hero, nullptr);
		server = std::make_unique<ReceiptServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		gameState()->actingPlayers.insert(WALKER);
		handler->setMovePoints(hero->id, 2000);
	}

	/// Sends the hero three tiles down in one command.
	void walkDown()
	{
		const auto from = hero->anchorPos();
		MoveHero pack({from + int3(0, 1, 0), from + int3(0, 2, 0), from + int3(0, 3, 0)}, EPathfindingLayer::LAND, hero->id, false);
		pack.player = WALKER;
		pack.requestID = 1;
		handler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, pack);
	}
};

TEST_F(HeroPathStopTest, AClearWayIsWalkedToItsEnd)
{
	ASSERT_NO_FATAL_FAILURE(begin(field()));
	const auto from = hero->anchorPos();
	walkDown();
	EXPECT_EQ(server->accepted, std::optional(true));
	EXPECT_EQ(server->steps, 3);
	EXPECT_EQ(hero->anchorPos(), from + int3(0, 3, 0));
}

TEST_F(HeroPathStopTest, APileOnTheWayEndsTheWalkWithoutARefusal)
{
	auto builder = field();
	builder.resource(start + int3(-1, 2, 0), GameResID(GameResID::WOOD), 5);
	ASSERT_NO_FATAL_FAILURE(begin(std::move(builder)));
	const auto from = hero->anchorPos();
	const auto wayTile = hero->visitablePos() + int3(0, 2, 0);
	ASSERT_FALSE(map()->getTile(wayTile).visitableObjects.empty());
	walkDown();
	EXPECT_TRUE(map()->getTile(wayTile).visitableObjects.empty()) << "the hero takes the pile";
	EXPECT_EQ(server->accepted, std::optional(true));
	EXPECT_EQ(server->steps, 2) << "no step is tried from a tile the hero never reached";
	EXPECT_EQ(hero->anchorPos(), from + int3(0, 1, 0));
}

TEST_F(HeroPathStopTest, AFightThatIsOverAtOnceEndsTheWalkWithoutARefusal)
{
	ASSERT_NO_FATAL_FAILURE(begin(field()));
	auto * enemy = findHeroByOwner(ENEMY);
	ASSERT_NE(enemy, nullptr);
	const auto enemyID = enemy->id;
	const auto from = hero->anchorPos();
	TryMoveHero place;
	place.id = enemyID;
	place.start = enemy->anchorPos();
	place.end = from + int3(0, 2, 0);
	place.result = TryMoveHero::TELEPORTATION;
	gameState()->apply(place);
	enemy->clearSlots(); // nobody is left to fight, so the battle is won as it starts
	walkDown();
	EXPECT_EQ(server->battles, 1);
	EXPECT_EQ(gameState()->getHero(enemyID), nullptr);
	EXPECT_EQ(server->accepted, std::optional(true));
	EXPECT_EQ(server->steps, 2);
	EXPECT_EQ(hero->anchorPos(), from + int3(0, 1, 0));
}
}
