/*
 * QuickLoadMatchTest.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"

#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/campaign/CampaignState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/mapping/CMapService.h"
#include "../../lib/rmg/CMapGenOptions.h"
#include "../../lib/rmg/CRmgTemplate.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/JsonDeserializer.h"

namespace
{
/// Every player has a zone, connected to the one of the next player.
std::unique_ptr<CRmgTemplate> templateFor(const std::string & playerCounts, int zones)
{
	JsonNode source;
	source["name"].String() = "Quick load";
	source["description"].String() = "Players " + playerCounts;
	source["minSize"].String() = "s";
	source["maxSize"].String() = "s";
	source["players"].String() = playerCounts;
	source["humans"].String() = "1-" + std::to_string(zones);
	source["allowedWaterContent"].Vector().emplace_back("none");
	for(int owner = 1; owner <= zones; ++owner)
	{
		auto & zone = source["zones"][std::to_string(owner)];
		zone["type"].String() = "playerStart";
		zone["size"].Integer() = 11;
		zone["owner"].Integer() = owner;
		zone["monsters"].String() = "weak";
		zone["playerTowns"]["castles"].Integer() = 1;
		if(owner == zones)
			continue;
		JsonNode connection;
		connection["a"].String() = std::to_string(owner);
		connection["b"].String() = std::to_string(owner + 1);
		source["connections"].Vector().push_back(connection);
	}
	auto result = std::make_unique<CRmgTemplate>();
	result->setId("test:quickLoad");
	JsonDeserializer reader(nullptr, source);
	result->serializeJson(reader);
	result->afterLoad();
	return result;
}

StartInfo matchOf(int seats)
{
	StartInfo result;
	result.mode = EStartMode::NEW_GAME;
	result.mapname = "Maps/Two";
	result.startTime = 1000;
	for(int i = 0; i < seats; ++i)
		result.playerInfos[PlayerColor(i)].color = PlayerColor(i);
	result.playerInfos[PlayerColor(0)].connectedPlayerIDs = {PlayerConnectionID::FIRST_HUMAN};
	return result;
}
}

/// A random map whose number of players is left to chance. The lobby holds as many seats as there may be players, and
/// the generator takes away those that it gives no town.
class QuickLoadRandomMapTest : public testing::Test
{
protected:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }

	std::unique_ptr<CRmgTemplate> mapTemplate;
	std::unique_ptr<CGameState> game;

	void start(int seats, int seed)
	{
		StartInfo lobby = matchOf(seats);
		lobby.mapname.clear();
		lobby.mapGenOptions = std::make_shared<CMapGenOptions>();
		lobby.mapGenOptions->setMapTemplate(mapTemplate.get());
		lobby.mapGenOptions->setWaterContent(EWaterContent::NONE);
		lobby.mapGenOptions->setMonsterStrength(EMonsterStrength::GLOBAL_NORMAL);
		lobby.mapGenOptions->setPlayerTypeForStandardPlayer(PlayerColor(0), EPlayerType::HUMAN);

		game = std::make_unique<CGameState>();
		game->preInit(LIBRARY);
		GameRandomizer randomizer(*game);
		randomizer.setSeed(seed);
		Load::ProgressAccumulator progress;
		CMapService mapService;
		game->init(&mapService, &lobby, randomizer, progress, false);
	}

	/// The number of players is drawn, so look for a draw that gives the wanted one.
	void startWith(int seats, size_t players)
	{
		constexpr int DRAWS = 40;
		for(int seed = 1; seed <= DRAWS; ++seed)
		{
			start(seats, seed);
			if(current().playerInfos.size() == players)
				return;
		}
		FAIL() << "No draw gave " << players << " players";
	}

	const StartInfo & current() const { return *std::as_const(*game).getStartInfo(); }
	const StartInfo & beforeGeneration() const { return *std::as_const(*game).getInitialStartInfo(); }

	void expectQuickLoad() const
	{
		const auto saved = CMemorySerializer::deepCopy(current());
		EXPECT_EQ(saved->differenceFromMatch(current()), std::nullopt);
	}
};

// Reported for Jebus Cross, a template for two to four players: quick load stayed grey with two opponents.
TEST_F(QuickLoadRandomMapTest, FewerPlayersThanTheTemplateAllows)
{
	mapTemplate = templateFor("2-4", 4);
	ASSERT_NO_FATAL_FAILURE(startWith(4, 3));
	ASSERT_EQ(beforeGeneration().playerInfos.size(), 4);
	expectQuickLoad();
}

// The same template with three opponents fills every seat. This case worked before.
TEST_F(QuickLoadRandomMapTest, AsManyPlayersAsTheTemplateAllows)
{
	mapTemplate = templateFor("2-4", 4);
	ASSERT_NO_FATAL_FAILURE(startWith(4, 4));
	ASSERT_EQ(beforeGeneration().playerInfos.size(), 4);
	expectQuickLoad();
}

// With a random template the lobby holds eight seats.
TEST_F(QuickLoadRandomMapTest, TemplateForTwoPlayers)
{
	mapTemplate = templateFor("2", 2);
	start(PlayerColor::PLAYER_LIMIT_I, 1337);
	ASSERT_EQ(beforeGeneration().playerInfos.size(), PlayerColor::PLAYER_LIMIT_I);
	ASSERT_EQ(current().playerInfos.size(), 2);
	expectQuickLoad();
}

TEST(QuickLoadMatchTest, NewNumbersOfConnectedPlayersKeepTheMatch)
{
	// A match description reads rules that only a loaded game has.
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto running = matchOf(2);
	auto saved = matchOf(2);
	saved.playerInfos[PlayerColor(0)].connectedPlayerIDs = {static_cast<PlayerConnectionID>(3)};
	EXPECT_EQ(saved.differenceFromMatch(running), std::nullopt);
}

TEST(QuickLoadMatchTest, SaveOfAnotherMatchIsRefused)
{
	// A match description reads rules that only a loaded game has.
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto running = matchOf(2);
	auto saved = running;
	saved.startTime += 1;
	EXPECT_TRUE(saved.differenceFromMatch(running));
	saved = running;
	saved.mapname = "Maps/Other";
	EXPECT_TRUE(saved.differenceFromMatch(running));
	saved = running;
	saved.difficulty += 1;
	EXPECT_TRUE(saved.differenceFromMatch(running));
	saved = running;
	saved.playerInfos.erase(PlayerColor(1));
	EXPECT_TRUE(saved.differenceFromMatch(running));
	saved = running;
	std::swap(saved.playerInfos[PlayerColor(0)].connectedPlayerIDs, saved.playerInfos[PlayerColor(1)].connectedPlayerIDs);
	EXPECT_TRUE(saved.differenceFromMatch(running));
}
