/*
 * RouteSearchTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/mapping/CMapService.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/CPathfinder.h"
#include "../../lib/pathfinder/NodeStorage.h"
#include "../../lib/pathfinder/PathfinderOptions.h"

namespace
{
/// Hands every tile around the source to the rules, whatever is known about it.
class CompleteStorage final : public NodeStorage
{
public:
	using NodeStorage::NodeStorage;
	void calculateNeighbours(std::vector<CGPathNode *> & result, const PathNodeInfo & source, EPathfindingLayer layer,
		const PathfinderConfig *, const CPathfinderHelper * helper) override
	{
		NeighbourTilesVector tiles;
		helper->calculateNeighbourTiles(tiles, source);
		result.clear();
		for(const auto & tile : tiles)
			if(auto * node = getNode(tile, layer); node->accessible != EPathAccessibility::NOT_SET)
				result.push_back(node);
	}
};

class CompleteConfig final : public PathfinderConfig
{
	std::unique_ptr<CPathfinderHelper> helper;
	const CGHeroInstance * hero;
public:
	CompleteConfig(CPathsInfo & out, const IGameInfoCallback & gameInfo, const CGHeroInstance * hero)
		: PathfinderConfig(std::make_shared<CompleteStorage>(out, hero), gameInfo, SingleHeroPathfinderConfig::buildRuleSet()), hero(hero)
	{
	}
	CPathfinderHelper * getOrCreatePathfinderHelper(const PathNodeInfo &, const IGameInfoCallback & gameInfo) override
	{
		if(!helper)
			helper = std::make_unique<CPathfinderHelper>(gameInfo, hero, options);
		return helper.get();
	}
};

class RouteSearchTest : public TinyMapGameTest, public ::testing::WithParamInterface<const char *>
{
protected:
	Services * gameServices() override { return LIBRARY; }

	/// Every node of both searches, on every layer.
	int compare(const CPathsInfo & expected, const CPathsInfo & actual) const
	{
		int reached = 0, different = 0;
		const auto size = gameState()->getMapSize();
		int3 tile;
		for(tile.z = 0; tile.z < size.z; ++tile.z)
			for(tile.y = 0; tile.y < size.y; ++tile.y)
				for(tile.x = 0; tile.x < size.x; ++tile.x)
					for(EPathfindingLayer layer = EPathfindingLayer::LAND; layer < EPathfindingLayer::NUM_LAYERS; layer.advance(1))
					{
						const auto * wanted = expected.getNode(tile, layer);
						const auto * found = actual.getNode(tile, layer);
						const auto before = [](const CGPathNode * node) { return node->theNodeBefore ? node->theNodeBefore->coord : int3(-1); };
						if(wanted->getCost() != found->getCost() || wanted->moveRemains != found->moveRemains || wanted->turns != found->turns
							|| wanted->action != found->action || before(wanted) != before(found))
						{
							if(++different <= 5)
								ADD_FAILURE() << tile.toString() << " layer " << layer.getNum() << " cost " << wanted->getCost() << " and " << found->getCost();
						}
						reached += wanted->reachable();
					}
		EXPECT_EQ(different, 0);
		return reached;
	}
};
}

/// The search leaves out steps that cannot improve a way. On real maps every hero must still get the result
/// of a search that puts each of them to the rules.
TEST_P(RouteSearchTest, findsWhatASearchThatTriesEveryStepFinds)
{
	const ResourcePath name(std::string("MAPS/") + GetParam(), EResType::MAP);
	if(!CResourceHandler::get()->existsResource(name))
		GTEST_SKIP() << "the map is not installed";
	CMapService service;
	const auto header = service.loadMapHeader(name);
	StartInfo startInfo;
	startInfo.mapname = name.getOriginalName();
	startInfo.mode = EStartMode::NEW_GAME;
	for(int index = 0; index < static_cast<int>(header->players.size()); ++index)
	{
		const auto & player = header->players[index];
		if(!player.canHumanPlay && !player.canComputerPlay)
			continue;
		auto & settings = startInfo.playerInfos[PlayerColor(index)];
		settings.color = PlayerColor(index);
		settings.name = "Player";
		settings.castle = player.defaultCastle();
		settings.hero = player.defaultHero();
		settings.bonus = PlayerStartingBonus::GOLD;
	}
	GameRandomizer randomizer(*gameState());
	randomizer.setSeed(7);
	Load::ProgressAccumulator progress;
	gameState()->init(&service, &startInfo, randomizer, progress, false);

	int searches = 0, reached = 0;
	for(const auto & [color, player] : gameState()->players)
	{
		if(!color.isValidPlayer())
			continue;
		auto & fog = gameState()->getPlayerTeam(color)->fogOfWarMap;
		std::fill(fog.begin(), fog.end(), 1);
		for(const auto * constHero : player.getHeroes())
		{
			auto * hero = gameState()->getHero(constHero->id);
			for(const int movement : {hero->movementPointsRemaining(), 137, 1})
				for(const bool ignoreGuards : {false, true})
				{
					hero->setMovementPoints(movement);
					CPathsInfo expected(gameState()->getMapSize(), hero), actual(gameState()->getMapSize(), hero);
					const auto complete = std::make_shared<CompleteConfig>(expected, *gameState(), hero);
					const auto usual = std::make_shared<SingleHeroPathfinderConfig>(actual, *gameState(), hero);
					for(PathfinderConfig * config : {static_cast<PathfinderConfig *>(complete.get()), static_cast<PathfinderConfig *>(usual.get())})
					{
						config->options.turnLimit = 5;
						config->options.ignoreGuards = ignoreGuards;
					}
					CPathfinder(*gameState(), complete).calculatePaths();
					CPathfinder(*gameState(), usual).calculatePaths();
					reached += compare(expected, actual);
					++searches;
				}
		}
	}
	EXPECT_GE(searches, 6);
	EXPECT_GT(reached, 100 * searches) << "heroes that get nowhere prove nothing";
}

INSTANTIATE_TEST_SUITE_P(Maps, RouteSearchTest, ::testing::Values("All for One", "Free for All", "Monk's Retreat"));
