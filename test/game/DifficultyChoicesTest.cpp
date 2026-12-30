/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../OriginalDataRequirement.h"
#include "../mock/TinyMapGameTest.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/StartInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/campaign/CampaignState.h"
#include "../../lib/gameState/HighScore.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGPandoraBox.h"
#include "../../lib/mapping/CMapEvent.h"
#include "../../lib/rmg/CMapGenOptions.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace difficultyChoicesTest
{

namespace
{
constexpr int LEVELS = 5;
const PlayerColor HUMAN(0);
const PlayerColor COMPUTER(1);

ResourceSet amounts(int woodAndOre, int others, int gold)
{
	ResourceSet result;
	result[EGameResID::WOOD] = result[EGameResID::ORE] = woodAndOre;
	result[EGameResID::MERCURY] = result[EGameResID::SULFUR] = result[EGameResID::CRYSTAL] = result[EGameResID::GEMS] = others;
	result[EGameResID::GOLD] = gold;
	return result;
}

const std::array<ResourceSet, LEVELS> & stepAmounts()
{
	static const std::array<ResourceSet, LEVELS> table = {
		amounts(30, 15, 30000), amounts(20, 10, 20000), amounts(15, 7, 15000), amounts(10, 4, 10000), amounts(0, 0, 0)};
	return table;
}

difficultyChoices::Choices choicesOf(int piece, int human, int computer)
{
	return {static_cast<EComputerPlay>(piece), static_cast<EStartingResources>(human), static_cast<EStartingResources>(computer)};
}

StartInfo startWith(const difficultyChoices::Choices & choices)
{
	StartInfo info;
	info.mode = EStartMode::NEW_GAME;
	info.difficulty = static_cast<ui8>(choices.play);
	info.startingResources = choices.human;
	info.computerStartingResources = choices.computer;
	return info;
}

/// Every combination of the three choices.
std::vector<difficultyChoices::Choices> allChoices()
{
	std::vector<difficultyChoices::Choices> result;
	for(int piece = 0; piece < LEVELS; ++piece)
		for(int human = 0; human < LEVELS; ++human)
			for(int computer = 0; computer < LEVELS; ++computer)
				result.push_back(choicesOf(piece, human, computer));
	return result;
}
}

TEST(DifficultyChoices, NamesRowsAndNumbersAgree)
{
	const std::array<std::string, LEVELS> pieces = {"pawn", "knight", "rook", "queen", "king"};
	const std::array<std::string, LEVELS> steps = {"lavish", "ample", "fair", "meagre", "none"};
	for(int level = 0; level < LEVELS; ++level)
	{
		EXPECT_EQ(difficultyChoices::key(static_cast<EComputerPlay>(level)), pieces[level]);
		EXPECT_EQ(difficultyChoices::key(static_cast<EStartingResources>(level)), steps[level]);
		EXPECT_EQ(difficultyChoices::configRow(static_cast<EStartingResources>(level)), pieces[level]);
		EXPECT_EQ(difficultyChoices::computerPlayFromKey(pieces[level]), static_cast<EComputerPlay>(level));
		EXPECT_EQ(difficultyChoices::startingResourcesFromKey(steps[level]), static_cast<EStartingResources>(level));
	}
	EXPECT_FALSE(difficultyChoices::computerPlayFromKey("lavish"));
	EXPECT_FALSE(difficultyChoices::startingResourcesFromKey("pawn"));
}

TEST(DifficultyChoices, AnOldLevelKeepsItsRating)
{
	const std::array<int, LEVELS> ratings = {80, 100, 130, 160, 200};
	for(int level = 0; level < LEVELS; ++level)
	{
		EXPECT_EQ(difficultyChoices::ofLevel(level), choicesOf(level, level, static_cast<int>(EStartingResources::MEAGRE)));
		EXPECT_EQ(difficultyChoices::ratingPercent(difficultyChoices::ofLevel(level)), ratings[level]);
	}
}

TEST(DifficultyChoices, RatingRisesWithEveryHarderChoice)
{
	const auto rating = [](int piece, int human, int computer) { return difficultyChoices::ratingPercent(choicesOf(piece, human, computer)); };
	EXPECT_EQ(rating(4, 1, 3), 150); // the default
	EXPECT_EQ(rating(4, 1, 0), 180);
	EXPECT_EQ(rating(4, 1, 4), 140);
	EXPECT_EQ(rating(4, 4, 0), 230);
	EXPECT_EQ(rating(0, 0, 4), 70);
	for(const auto & choices : allChoices())
	{
		const int piece = static_cast<int>(choices.play);
		const int human = static_cast<int>(choices.human);
		const int computer = static_cast<int>(choices.computer);
		if(computer > 0)
		{
			EXPECT_LE(rating(piece, human, computer), rating(piece, human, computer - 1));
		}
		if(human > 0)
		{
			EXPECT_GE(rating(piece, human, computer), rating(piece, human - 1, computer));
		}
		if(piece > 0)
		{
			EXPECT_GE(rating(piece, human, computer), rating(piece - 1, human, computer));
		}
	}
}

TEST(DifficultyChoices, HighScoresUseTheRating)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	HighScoreParameter param{};
	param.day = 40;
	param.townAmount = 5;
	param.difficulty = 4;
	param.startingResources = EStartingResources::AMPLE;
	param.computerStartingResources = EStartingResources::LAVISH;
	HighScoreCalculation calculation;
	calculation.parameters = {param};
	const auto result = calculation.calculate();
	EXPECT_EQ(result.basic, 195);
	EXPECT_EQ(result.total, 351); // 180%
}

TEST(DifficultyChoices, StartInfoKeepsEveryChoice)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const auto & choices : allChoices())
	{
		auto source = startWith(choices);
		CMemorySerializer wire;
		source.serialize(wire.oser);
		StartInfo target;
		target.serialize(wire.iser);
		EXPECT_EQ(target.getDifficultyChoices(), choices);
		EXPECT_EQ(source.copyForInitialization()->getDifficultyChoices(), choices);
	}
}

TEST(DifficultyChoices, OlderFormatsHaveOneLevelAndFullPlay)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const bool before : {false, true})
		for(const auto & choices : allChoices())
		{
			auto source = startWith(choices);
			source.savedBeforeChoices = before;
			CMemorySerializer older;
			older.oser.version = ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS;
			older.iser.version = ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS;
			if((!before && choices.play != EComputerPlay::KING) || choices != difficultyChoices::ofLevel(static_cast<int>(choices.play)))
			{
				EXPECT_THROW(source.serialize(older.oser), std::runtime_error);
				continue;
			}
			source.serialize(older.oser);
			StartInfo target;
			target.serialize(older.iser);
			EXPECT_EQ(target.getDifficultyChoices(), choices);
			EXPECT_TRUE(target.savedBeforeChoices);
		}
}

TEST(DifficultyChoices, AMatchFromBeforeTheSplitKeepsFullPlayUntilANewChoice)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto old = startWith(difficultyChoices::ofLevel(0));
	old.savedBeforeChoices = true;
	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS;
	older.iser.version = ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS;
	old.serialize(older.oser);
	StartInfo loaded;
	loaded.serialize(older.iser);
	EXPECT_EQ(loaded.getComputerPlay(), EComputerPlay::KING);
	EXPECT_EQ(static_cast<int>(loaded.getDifficulty()), 0);

	CMemorySerializer current;
	loaded.serialize(current.oser);
	StartInfo again;
	again.serialize(current.iser);
	EXPECT_EQ(again.getComputerPlay(), EComputerPlay::KING);
	EXPECT_EQ(static_cast<int>(again.getDifficulty()), 0);
	EXPECT_EQ(again.copyForInitialization()->getComputerPlay(), EComputerPlay::KING) << "a restart is the same match";

	again.setDifficultyLevel(0);
	EXPECT_EQ(again.getComputerPlay(), EComputerPlay::PAWN) << "the next scenario of a campaign";
}

TEST(DifficultyChoices, ANewPawnMatchStaysPawn)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto source = startWith(choicesOf(0, 1, 3));
	CMemorySerializer wire;
	source.serialize(wire.oser);
	StartInfo target;
	target.savedBeforeChoices = true;
	target.serialize(wire.iser);
	EXPECT_EQ(target.getComputerPlay(), EComputerPlay::PAWN);
}

TEST(DifficultyChoices, AMatchWithOtherResourcesIsNotTheRunningOne)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto running = startWith(choicesOf(4, 1, 3));
	EXPECT_FALSE(running.differenceFromMatch(running));
	auto saved = running;
	saved.startingResources = EStartingResources::NONE;
	EXPECT_TRUE(saved.differenceFromMatch(running));
	saved = running;
	saved.computerStartingResources = EStartingResources::NONE;
	EXPECT_TRUE(saved.differenceFromMatch(running));
}

/// Parameters: chess piece, human step and computer step, chosen independently.
class DifficultyWorldTest : public TinyMapGameTest, public ::testing::WithParamInterface<std::tuple<int, int, int>>
{
protected:
	int piece() const { return std::get<0>(GetParam()); }
	int human() const { return std::get<1>(GetParam()); }
	int computer() const { return std::get<2>(GetParam()); }

	Services * gameServices() override { return LIBRARY; }

	void configurePlayer(PlayerSettings & settings) const override
	{
		settings.bonus = PlayerStartingBonus::ARTIFACT; // The only one that adds no resources.
		if(settings.color == COMPUTER)
			settings.connectedPlayerIDs.clear();
	}

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.difficulty = static_cast<ui8>(piece());
		info.savedBeforeChoices = false; // The fixture's worlds are of that kind.
		info.startingResources = static_cast<EStartingResources>(human());
		info.computerStartingResources = static_cast<EStartingResources>(computer());
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		// One box for each piece.
		int number = 0;
		for(auto * box : findAll<CGPandoraBox>())
			box->presentOnDifficulties = MapDifficultySet(static_cast<uint8_t>(1 << number++));
		ASSERT_EQ(number, LEVELS);
	}

	void begin()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(HUMAN).playerActive(COMPUTER)
			.hero({8, 8, 0}, HeroTypeID(0), HUMAN).hero({30, 30, 0}, HeroTypeID(20), COMPUTER);
		for(int number = 0; number < LEVELS; ++number)
			builder.pandora({4 + 4 * number, 20, 0});
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		ASSERT_TRUE(gameState()->getPlayerState(HUMAN)->isHuman());
		ASSERT_FALSE(gameState()->getPlayerState(COMPUTER)->isHuman());
	}
};

TEST_P(DifficultyWorldTest, EachSideFollowsItsStepAndObjectsThePiece)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto difference = [this](PlayerColor player, const ResourceSet & expected)
	{
		return gameState()->getPlayerState(player)->resources - expected;
	};
	EXPECT_FALSE(difference(HUMAN, stepAmounts()[human()]).nonZero());
	EXPECT_FALSE(difference(COMPUTER, stepAmounts()[computer()]).nonZero());

	const auto boxes = findAll<CGPandoraBox>();
	ASSERT_EQ(boxes.size(), 1);
	EXPECT_EQ(boxes.front()->anchorPos(), int3(4 + 4 * piece(), 20, 0));

	CMapEvent event;
	for(int number = 0; number < LEVELS; ++number)
	{
		event.affectedDifficulties = MapDifficultySet(static_cast<uint8_t>(1 << number));
		EXPECT_EQ(event.affectsDifficulty(gameState()->getStartInfo()->getDifficulty()), number == piece());
	}
	EXPECT_EQ(static_cast<int>(CCallback(gameState(), COMPUTER, nullptr).getStartInfo()->getComputerPlay()), piece());
}

TEST_P(DifficultyWorldTest, NoChoiceImpressesWanderingCreatures)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	for(const auto player : {HUMAN, COMPUTER})
		EXPECT_EQ(findHeroByOwner(player)->valOfBonuses(BonusType::WANDERING_CREATURES_JOIN_BONUS), 0);
}

TEST_P(DifficultyWorldTest, IncomeOfTheComputerIsOrdinaryForEveryChoice)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const ResourceSet extra = amounts(70, 70, 7000);
	for(const auto player : {HUMAN, COMPUTER})
	{
		const auto * state = gameState()->getPlayerState(player);
		const auto gained = state->dailyResourceIncome(extra) - state->dailyResourceIncome(ResourceSet());
		EXPECT_FALSE((gained - extra).nonZero()) << player.toString();
	}
}

TEST_P(DifficultyWorldTest, ASavedMatchKeepsEveryChoice)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	const auto expected = choicesOf(piece(), human(), computer());
	EXPECT_EQ(loaded.getStartInfo()->getDifficultyChoices(), expected);
	EXPECT_EQ(loaded.getInitialStartInfo()->getDifficultyChoices(), expected);
}

INSTANTIATE_TEST_SUITE_P(Choices, DifficultyWorldTest, ::testing::Values(
	std::tuple(4, 1, 3), std::tuple(0, 0, 4), std::tuple(1, 2, 1), std::tuple(2, 3, 2), std::tuple(3, 4, 0), std::tuple(4, 4, 0)));
}
