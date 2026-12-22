/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleAdventureSpecialtyFixture.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/BattleLayout.h"
#include "../../lib/callback/BattleAISelection.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/NeutralEncounter.h"
#include "../../lib/pathfinder/PathfinderCache.h"
#include "../../lib/pathfinder/PathfinderOptions.h"
#include "../../server/CGameHandler.h"
#include "../../server/battles/BattleProcessor.h"

#include <numeric>

namespace
{
using namespace castleSpecialtyTest;

/// A hero of the human player, a neutral army five tiles to the east, and paths as the client has them.
class NeutralEncounterTest : public CastleSpecialtyFixture
{
protected:
	static inline const int3 armyAnchor{15, 10, 0};

	CGHeroInstance * hero = nullptr;
	CGCreature * army = nullptr;
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;

	void start(int count = 20, const std::function<void(TinyH3M::TinyH3MBuilder &)> & addObjects = {})
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PLAYER)
			.hero({10, 10, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PLAYER)
				.heroGarrison({{creature("core:pikeman"), 20}})
			.monster(armyAnchor, creature("core:gnoll"), count, static_cast<int8_t>(CGCreature::Character::HOSTILE));
		if(addObjects)
			addObjects(builder);
		startWithMap(std::move(builder));
		hero = findHeroAt({10, 10, 0});
		army = findFirst<CGCreature>();
		ASSERT_TRUE(hero && army);
		army->agression = 10;
		army->neverFlees = true;
		revealMap(PLAYER);
		gameState()->players.at(PLAYER).human = true;
		server = std::make_unique<GameHandlerTestServer>(gameState(), PLAYER);
		handler = std::make_unique<CGameHandler>(*server, gameState());
		gameState()->actingPlayers.insert(PLAYER);
		handler->setMovePoints(hero->id, 20000);
	}

	CGPath pathTo(const int3 & tile) const
	{
		PathfinderCache paths(gameState().get(), PathfinderOptions(*gameState()));
		CGPath path;
		EXPECT_TRUE(paths.getPathsInfo(hero)->getPath(path, tile));
		return path;
	}

	const CGCreature * question(const CGPath & path, size_t from, bool enabled = true, ObjectInstanceID agreed = {}) const
	{
		return neutralEncounter::armyToAskAbout(*gameState(), *hero, path.nodes, from, enabled, agreed);
	}

	bool step(const CGPathNode & node) const
	{
		return handler->moveHero(hero->id, hero->convertFromVisitablePos(node.coord), EMovementMode::STANDARD, false, PLAYER, node.layer);
	}

	/// Walks along the path until the player has to be asked; returns the index of the node the hero stands on.
	size_t walkUntilAsked(const CGPath & path) const
	{
		size_t at = path.nodes.size() - 1;
		while(at > 0 && !question(path, at))
		{
			EXPECT_TRUE(step(path.nodes[at - 1]));
			EXPECT_EQ(gameState()->getBattle(PLAYER), nullptr) << "a fight started without the question";
			if(gameState()->getBattle(PLAYER))
				break;
			--at;
		}
		return at;
	}

	CGPathNode node(const int3 & tile, EPathfindingLayer layer, EPathAccessibility accessible) const
	{
		CGPathNode result;
		result.coord = tile;
		result.layer = layer;
		result.accessible = accessible;
		result.turns = 0;
		result.action = EPathNodeAction::NORMAL;
		return result;
	}
};
}

TEST_F(NeutralEncounterTest, ClickingTheArmyAsksOnTheLastTileBeforeTheFight)
{
	ASSERT_NO_FATAL_FAILURE(start());
	const auto path = pathTo(army->visitablePos());
	const auto start = hero->visitablePos();
	EXPECT_EQ(question(path, path.nodes.size() - 1), nullptr) << "Far away there is nothing to ask yet";

	const size_t at = walkUntilAsked(path);
	ASSERT_GT(at, 0u);
	EXPECT_EQ(question(path, at), army);
	EXPECT_NE(hero->visitablePos(), start) << "The hero walked up to the army first";
	EXPECT_EQ(hero->visitablePos(), path.nodes[at].coord);

	// Retreat requests nothing. Attack requests exactly this step, which must be the fight.
	const auto movement = hero->movementPointsRemaining();
	EXPECT_EQ(question(path, at, true, army->id), nullptr);
	ASSERT_TRUE(step(path.nodes[at - 1]));
	EXPECT_NE(gameState()->getBattle(PLAYER), nullptr);
	EXPECT_LT(hero->movementPointsRemaining(), movement) << "The step before the fight is what costs Movement";
}

TEST_F(NeutralEncounterTest, AStepOntoAGuardedTileAsksToo)
{
	ASSERT_NO_FATAL_FAILURE(start());
	const auto guarded = army->visitablePos() + int3(-1, 1, 0);
	ASSERT_EQ(map()->guardingCreaturePosition(guarded), army->visitablePos());
	const auto path = pathTo(guarded);
	const size_t at = walkUntilAsked(path);
	ASSERT_EQ(at, 1u);
	EXPECT_EQ(question(path, at), army);
	ASSERT_TRUE(step(path.nodes[0]));
	EXPECT_NE(gameState()->getBattle(PLAYER), nullptr);
}

TEST_F(NeutralEncounterTest, TheHeroBesideTheArmyIsAskedAboutAttackingIt)
{
	ASSERT_NO_FATAL_FAILURE(start());
	map()->moveObject(hero->id, army->visitablePos() + int3(-1, 0, 0) + hero->getVisitableOffset());
	const auto path = pathTo(army->visitablePos());
	ASSERT_EQ(path.nodes.size(), 2u);
	EXPECT_EQ(question(path, 1), army);
}

TEST_F(NeutralEncounterTest, NobodyIsAskedWhenSwitchedOffOrForAComputerPlayer)
{
	ASSERT_NO_FATAL_FAILURE(start());
	const auto path = pathTo(army->visitablePos());
	const size_t at = walkUntilAsked(path);
	ASSERT_EQ(question(path, at), army);
	EXPECT_EQ(question(path, at, false), nullptr);
	gameState()->players.at(PLAYER).human = false;
	EXPECT_EQ(question(path, at), nullptr);
}

TEST_F(NeutralEncounterTest, AnUnseenArmyIsNotGivenAway)
{
	ASSERT_NO_FATAL_FAILURE(start());
	const auto path = pathTo(army->visitablePos());
	const size_t at = walkUntilAsked(path);
	ASSERT_EQ(question(path, at), army);
	setMapVisibility(PLAYER, false);
	EXPECT_EQ(question(path, at), nullptr);
}

TEST_F(NeutralEncounterTest, AGuardedResourceIsTakenWithoutAFightAndWithoutAQuestion)
{
	const int3 pile = armyAnchor + int3(-1, 1, 0);
	ASSERT_NO_FATAL_FAILURE(start(20, [&](auto & builder) { builder.resource(pile, GameResID(GameResID::WOOD), 5); }));
	const auto * resource = findObjectAt(pile);
	ASSERT_NE(resource, nullptr);
	const auto tile = resource->visitablePos();
	ASSERT_TRUE(map()->guardingCreaturePosition(tile).isValid());
	EXPECT_EQ(neutralEncounter::armyMetAt(*gameState(), *hero, node(tile, EPathfindingLayer::LAND, EPathAccessibility::BLOCKVIS)), nullptr);

	map()->moveObject(hero->id, tile + int3(-1, 0, 0) + hero->getVisitableOffset());
	ASSERT_TRUE(step(node(tile, EPathfindingLayer::LAND, EPathAccessibility::BLOCKVIS)));
	EXPECT_EQ(gameState()->getBattle(PLAYER), nullptr) << "The rule must agree with the server";
}

TEST_F(NeutralEncounterTest, OtherGuardedPlacesAreNotAskedAbout)
{
	ASSERT_NO_FATAL_FAILURE(start(20, [](auto & builder)
	{
		builder.playerActive(PlayerColor(1))
			.town({25, 25, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({{creature("core:pikeman"), 5}})
			.hero({20, 30, 0}, HeroTypeID(HeroTypeID::decode("core:valeska")), PlayerColor(1))
				.heroGarrison({{creature("core:pikeman"), 5}})
			.dwelling({30, 15, 0}, MapObjectSubID(56), PlayerColor::NEUTRAL)
			.mine({30, 8, 0}, MapObjectSubID(0), PlayerColor::NEUTRAL);
	}));
	int checked = 0;
	for(const auto * object : map()->getObjects<CGObjectInstance>())
	{
		if(object == hero || object == army || !object->isVisitable())
			continue;
		++checked;
		EXPECT_EQ(neutralEncounter::armyMetAt(*gameState(), *hero,
			node(object->visitablePos(), EPathfindingLayer::LAND, EPathAccessibility::BLOCKVIS)), nullptr) << object->getObjGroupIndex().getNum();
	}
	EXPECT_GE(checked, 4);
}

TEST_F(NeutralEncounterTest, AFlyingHeroIsAskedWhereItCanStillLand)
{
	ASSERT_NO_FATAL_FAILURE(start());
	const auto target = army->visitablePos() + int3(-1, 0, 0);
	const std::vector<CGPathNode> nodes = {
		node(target, EPathfindingLayer::LAND, EPathAccessibility::GUARDED),
		node(target + int3(-1, 0, 0), EPathfindingLayer::AIR, EPathAccessibility::FLYABLE),
		node(target + int3(-2, 0, 0), EPathfindingLayer::AIR, EPathAccessibility::FLYABLE),
		node(target + int3(-3, 0, 0), EPathfindingLayer::LAND, EPathAccessibility::ACCESSIBLE),
		node(target + int3(-4, 0, 0), EPathfindingLayer::LAND, EPathAccessibility::ACCESSIBLE)};
	EXPECT_EQ(question({nodes}, 4), nullptr);
	EXPECT_EQ(question({nodes}, 3), army) << "Past this tile the hero could not stop before the fight";

	auto later = nodes;
	later[0].turns = 1;
	EXPECT_EQ(question({later}, 3), nullptr) << "The fight is not reached this turn";
}

TEST_F(NeutralEncounterTest, TheShownArmyIsTheArmyInTheBattle)
{
	for(const int count : {1, 2, 9, 20, 333, 4000})
	{
		SCOPED_TRACE(count);
		ASSERT_NO_FATAL_FAILURE(start(count));
		const auto formation = army->getBattleFormation(hero);
		const auto * type = army->getCreature();
		EXPECT_EQ(std::accumulate(formation.stacks.begin(), formation.stacks.end(), 0), army->getStackCount(SlotID(0)));

		const auto path = pathTo(army->visitablePos());
		const size_t at = walkUntilAsked(path);
		ASSERT_TRUE(step(path.nodes[at - 1]));
		ASSERT_NE(gameState()->getBattle(PLAYER), nullptr);
		ASSERT_EQ(army->Slots().size(), formation.stacks.size());
		for(size_t slot = 0; slot < formation.stacks.size(); ++slot)
		{
			const auto & stack = army->getStack(SlotID(static_cast<si32>(slot)));
			EXPECT_EQ(stack.getCount(), formation.stacks[slot]);
			EXPECT_EQ(stack.getCreature() != type, formation.upgradedStack == slot);
		}
		handler.reset();
		TearDown();
		SetUp();
	}
}

TEST_F(NeutralEncounterTest, AReplayKeepsTheBattlefield)
{
	ASSERT_NO_FATAL_FAILURE(start());
	handler->battles->startBattle(hero, army);
	const auto * battle = gameState()->getBattle(PLAYER);
	ASSERT_NE(battle, nullptr);
	const auto battlefield = battle->battlefieldType;
	for(int attempt = 0; attempt < 12; ++attempt)
	{
		battle = gameState()->getBattle(PLAYER);
		const auto layout = battle->getLayout();
		handler->battles->restartBattle(battle->getBattleID(), hero, army, battle->getLocation(), hero, nullptr, layout, nullptr);
		battle = gameState()->getBattle(PLAYER);
		ASSERT_NE(battle, nullptr);
		EXPECT_EQ(battle->battlefieldType, battlefield);
	}
}

TEST(NeutralFightChoice, AppliesToTheChosenArmyAndToItsFirstAttemptOnly)
{
	const ObjectInstanceID army(7);
	const ObjectInstanceID other(8);
	const neutralEncounter::FightChoice quick{army, true};
	const neutralEncounter::FightChoice byHand{army, false};
	for(const bool setting : {false, true})
	{
		EXPECT_EQ(neutralEncounter::wantsQuickCombat(std::nullopt, army, setting), setting);
		EXPECT_EQ(neutralEncounter::wantsQuickCombat(quick, other, setting), setting);
		EXPECT_TRUE(neutralEncounter::wantsQuickCombat(quick, army, setting));
		EXPECT_FALSE(neutralEncounter::wantsQuickCombat(byHand, army, setting));
	}

	EXPECT_TRUE(battleAISelection::automaticBattle(true, true, true, false, false));
	EXPECT_FALSE(battleAISelection::automaticBattle(true, true, false, false, false));
	EXPECT_FALSE(battleAISelection::automaticBattle(true, false, true, false, false)) << "The replay is fought by hand";
	EXPECT_TRUE(battleAISelection::automaticBattle(true, true, false, false, true)) << "Forced quick combat overrides Attack";
}
