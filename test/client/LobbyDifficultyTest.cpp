/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../client/lobby/LobbyDifficulty.h"
#include "../../client/lobby/DifficultyCardLayout.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
JsonNode general(std::optional<int> piece, std::optional<int> resources, std::optional<int> old)
{
	JsonNode node;
	if(piece)
		node["lastComputerPlay"].Integer() = *piece;
	if(resources)
		node["lastStartingResources"].Integer() = *resources;
	if(old)
		node["lastDifficulty"].Integer() = *old;
	return node;
}
}

TEST(LobbyDifficulty, NewProfileStartsWithKingAndAmple)
{
	const JsonNode schema(JsonPath::builtin("config/schemas/settings.json"));
	const JsonNode & declared = schema["properties"]["general"]["properties"];
	JsonNode defaults;
	for(const std::string name : {"lastComputerPlay", "lastStartingResources", "lastDifficulty"})
		defaults[name] = declared[name]["default"];
	const lobbyDifficulty::Choices expected{EComputerPlay::KING, EStartingResources::AMPLE};
	EXPECT_EQ(lobbyDifficulty::remembered(defaults), expected);
	EXPECT_EQ(lobbyDifficulty::remembered(JsonNode()), expected);
}

TEST(LobbyDifficulty, RemembersBothChoices)
{
	for(int piece = 0; piece < 5; ++piece)
		for(int step = 0; step < 5; ++step)
		{
			const auto choices = lobbyDifficulty::remembered(general(piece, step, 2));
			EXPECT_EQ(static_cast<int>(choices.play), piece);
			EXPECT_EQ(static_cast<int>(choices.resources), step);
		}
}

TEST(LobbyDifficulty, TheDifficultyOfEarlierVersionsKeepsItsResources)
{
	for(int old = 0; old < 5; ++old)
	{
		const auto choices = lobbyDifficulty::remembered(general(4, -1, old));
		EXPECT_EQ(choices.play, EComputerPlay::KING);
		EXPECT_EQ(static_cast<int>(choices.resources), old);
	}
	const auto wild = lobbyDifficulty::remembered(general(99, 99, std::nullopt));
	EXPECT_EQ(wild.play, EComputerPlay::KING);
	EXPECT_EQ(wild.resources, EStartingResources::NONE);
}

class LobbyDifficultyHelpTest : public ::testing::Test
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }

protected:
	std::string help(EStartingResources step) const
	{
		return lobbyDifficulty::help(step, difficultyChoices::allowance(step), *LIBRARY->generaltexth);
	}
};

TEST_F(LobbyDifficultyHelpTest, StepsNameWhatBothSidesGet)
{
	EXPECT_EQ(help(EStartingResources::AMPLE), "{Ample Starting Resources}\n\n"
		"You start with 20000 Gold, 20 each of Wood and Ore, and 10 each of Mercury, Sulfur, Crystal and Gems.\n\n"
		"Each computer player starts with 7500 Gold, 10 each of Wood and Ore, and 4 each of Mercury, Sulfur, Crystal and Gems.");
	EXPECT_EQ(help(EStartingResources::LAVISH), "{Lavish Starting Resources}\n\n"
		"You start with 30000 Gold, 30 each of Wood and Ore, and 15 each of Mercury, Sulfur, Crystal and Gems."
		" Wandering creatures are more likely to flee from you.\n\n"
		"Each computer player starts with 5000 Gold, 5 each of Wood and Ore, and 2 each of Mercury, Sulfur, Crystal and Gems."
		" Its Gold income is 25% lower all game.");
	EXPECT_EQ(help(EStartingResources::NONE), "{No Starting Resources}\n\nYou start with nothing.\n\n"
		"Each computer player starts with 10000 Gold, 15 each of Wood and Ore, and 7 each of Mercury, Sulfur, Crystal and Gems."
		" Its income is higher all game: 50% more Gold, and more of every other resource.");
}

TEST_F(LobbyDifficultyHelpTest, UnevenAmountsOfAModAreListedOneByOne)
{
	auto allowance = difficultyChoices::allowance(EStartingResources::FAIR);
	allowance.human[EGameResID::ORE] = 3;
	EXPECT_NE(lobbyDifficulty::help(EStartingResources::FAIR, allowance, *LIBRARY->generaltexth).find(
		"15000 Gold, 15 Wood, 3 Ore, 7 Mercury, 7 Sulfur, 7 Crystal and 7 Gems"), std::string::npos);
}

TEST_F(LobbyDifficultyHelpTest, PiecesPromiseNothingThatDoesNotExistYet)
{
	const auto & texts = *LIBRARY->generaltexth;
	for(const auto piece : {EComputerPlay::PAWN, EComputerPlay::KNIGHT, EComputerPlay::ROOK, EComputerPlay::QUEEN, EComputerPlay::KING})
	{
		EXPECT_EQ(lobbyDifficulty::help(piece, texts), "{" + lobbyDifficulty::name(piece, texts)
			+ "}\n\nHow well the computer plays. Play differences arrive in a later beta.");
		const std::string waiting = "vcmi.lobby.computerPlay." + difficultyChoices::key(piece) + ".help";
		EXPECT_NE(texts.translate(waiting), waiting);
	}
}

TEST(ScenarioCardLayout, BoxesFollowTheApprovedPicture)
{
	using namespace scenarioCardLayout;
	EXPECT_EQ(VICTORY_TOP, 245);
	EXPECT_EQ(LOSS_TOP, 283);
	EXPECT_EQ(FLAGS_TOP, 327);
	EXPECT_EQ(DIFFICULTY_TOP, 360);
	EXPECT_LE(DESCRIPTION_TEXT_TOP + DESCRIPTION_TEXT_HEIGHT, VICTORY_TOP - 7);
}

TEST(DifficultyCardLayout, ResourcesSitUnderThePiecesInsideTheCard)
{
	using namespace difficultyCardLayout;
	EXPECT_EQ(HEIGHT, 137);
	EXPECT_EQ(scenarioCardLayout::DIFFICULTY_TOP + HEIGHT, 497);
	EXPECT_LE(PIECE_LEFT + 5 * PIECE_PITCH, RATING_LEFT);
	EXPECT_LE(STEP_LEFT + 4 * STEP_PITCH + STEP_WIDTH, WIDTH);
	EXPECT_LE(STEP_TOP + STEP_HEIGHT, AMOUNTS_TOP);
	EXPECT_LE(AMOUNTS_TOP + 18, RESOURCES_HEIGHT);
}
