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
using difficultyChoices::Choices;

JsonNode general(const std::map<std::string, int> & values)
{
	JsonNode node;
	for(const auto & [name, value] : values)
		node[name].Integer() = value;
	return node;
}
}

TEST(LobbyDifficulty, NewProfileStartsWithKingAmpleAndMeagre)
{
	const JsonNode schema(JsonPath::builtin("config/schemas/settings.json"));
	const JsonNode & declared = schema["properties"]["general"]["properties"];
	JsonNode defaults;
	for(const std::string name : {"lastComputerPlay", "lastStartingResources", "lastComputerStartingResources", "lastDifficulty"})
	{
		ASSERT_TRUE(declared[name]["default"].isNumber()) << name;
		defaults[name] = declared[name]["default"];
	}
	const Choices expected{EComputerPlay::KING, EStartingResources::AMPLE, EStartingResources::MEAGRE};
	EXPECT_EQ(lobbyDifficulty::remembered(defaults), expected);
	EXPECT_EQ(lobbyDifficulty::remembered(JsonNode()), expected);
}

TEST(LobbyDifficulty, RemembersEveryChoice)
{
	const auto choices = lobbyDifficulty::remembered(general({{"lastComputerPlay", 1}, {"lastStartingResources", 0},
		{"lastComputerStartingResources", 2}, {"lastDifficulty", 2}}));
	EXPECT_EQ(choices, (Choices{EComputerPlay::KNIGHT, EStartingResources::LAVISH, EStartingResources::FAIR}));
}

TEST(LobbyDifficulty, TheDifficultyOfEarlierVersionsKeepsItsResources)
{
	for(int old = 0; old < 5; ++old)
	{
		auto expected = difficultyChoices::ofLevel(old);
		expected.play = EComputerPlay::KING;
		EXPECT_EQ(lobbyDifficulty::remembered(general({{"lastComputerPlay", 4}, {"lastStartingResources", -1},
			{"lastDifficulty", old}})), expected);
	}
	EXPECT_EQ(lobbyDifficulty::remembered(general({{"lastComputerPlay", 99}, {"lastStartingResources", 99}})),
		(Choices{EComputerPlay::KING, EStartingResources::NONE, EStartingResources::MEAGRE}));
}

class LobbyDifficultyHelpTest : public ::testing::Test
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }
};

const std::string EVERY_STEP = "\n"
	"\nLavish: 30000 Gold, 30 Wood and Ore, 15 of each other"
	"\nAmple: 20000 Gold, 20 Wood and Ore, 10 of each other"
	"\nFair: 15000 Gold, 15 Wood and Ore, 7 of each other"
	"\nMeagre: 10000 Gold, 10 Wood and Ore, 4 of each other"
	"\nNone: nothing";

TEST_F(LobbyDifficultyHelpTest, ResourcesSayWhoseTheyAreAndWhatEveryStepGives)
{
	const auto & translator = *LIBRARY->generaltexth;
	EXPECT_EQ(lobbyDifficulty::help(EResourceOwner::HUMAN, EStartingResources::AMPLE, translator), "{Your Starting Resources}\n\n"
		"Sets the resources you have on the first day; your income stays the same.\n\n"
		"{Ample}: you start with 20000 Gold, 20 Wood and Ore, 10 of each other." + EVERY_STEP);
	EXPECT_EQ(lobbyDifficulty::help(EResourceOwner::COMPUTER, EStartingResources::NONE, translator), "{Computer's Starting Resources}\n\n"
		"Sets the resources each computer player has on the first day; its income and how well it plays stay the same.\n\n"
		"{None}: each computer player starts with nothing." + EVERY_STEP);
}

TEST_F(LobbyDifficultyHelpTest, WithoutAKnownStepOnlyTheTableIsShown)
{
	EXPECT_EQ(lobbyDifficulty::help(EResourceOwner::COMPUTER, std::nullopt, *LIBRARY->generaltexth), "{Computer's Starting Resources}\n\n"
		"Sets the resources each computer player has on the first day; its income and how well it plays stay the same." + EVERY_STEP);
}

TEST_F(LobbyDifficultyHelpTest, AnOlderMatchNamesNoStepForTheComputer)
{
	EXPECT_EQ(lobbyDifficulty::asSaved(*LIBRARY->generaltexth), "As saved");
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
	EXPECT_EQ(LOWER_TOP + VICTORY_DROP, 270);
	EXPECT_EQ(LOWER_TOP + LOSS_DROP, 308);
	EXPECT_EQ(LOWER_TOP + FLAGS_DROP, 352);
	EXPECT_EQ(LOWER_TOP + LAST_BOX_DROP, 385);
}

TEST(ScenarioCardLayout, TextsKeepTheirRoom)
{
	using namespace scenarioCardLayout;
	constexpr int SMALL_LINE = 16;
	EXPECT_GE(LOWER_TOP - DESCRIPTION_BOTTOM_GAP - MATCH_TOP - DESCRIPTION_TEXT_DROP, 6 * SMALL_LINE);
	// The summary stays inside its box, which ends above the buttons under it.
	EXPECT_LT(SUMMARY_TEXT_TOP, SUMMARY_TOP + stripsHeight(std::span(SUMMARY_STRIPS).first(2)));
	EXPECT_EQ(SUMMARY_TOP + stripsHeight(SUMMARY_STRIPS), MAP_STEP_TOP);
}

TEST(DifficultyCardLayout, EachBoxOfResourcesHoldsItsRowsAndNoneOverlap)
{
	using namespace difficultyCardLayout;
	EXPECT_LE(PIECE_LEFT + 5 * PIECE_PITCH, RATING_LEFT);
	EXPECT_LE(STRIPS[0].height, HUMAN_RESOURCES_TOP);
	EXPECT_LT(HUMAN_RESOURCES_TOP + RESOURCES_HEIGHT, COMPUTER_RESOURCES_TOP);
	EXPECT_LE(COMPUTER_RESOURCES_TOP + RESOURCES_HEIGHT, HEIGHT);
	EXPECT_EQ(STRIPS[2].source, STRIPS[6].source) << "both boxes have one frame";
	EXPECT_LT(PREVIOUS_LEFT + ARROW_SIZE, NEXT_LEFT);
	EXPECT_LT(NEXT_LEFT + ARROW_SIZE, WIDTH);
	EXPECT_GT(ARROW_TOP, 0);
	EXPECT_LT(ARROW_TOP + ARROW_SIZE, RESOURCES_HEIGHT);
}
