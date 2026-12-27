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

const std::array<ResourceSet, LEVELS> & humanAmounts()
{
	static const std::array<ResourceSet, LEVELS> table = {
		amounts(30, 15, 30000), amounts(20, 10, 20000), amounts(15, 7, 15000), amounts(10, 4, 10000), amounts(0, 0, 0)};
	return table;
}

const std::array<ResourceSet, LEVELS> & computerAmounts()
{
	static const std::array<ResourceSet, LEVELS> table = {
		amounts(5, 2, 5000), amounts(10, 4, 7500), amounts(15, 7, 10000), amounts(15, 7, 10000), amounts(15, 7, 10000)};
	return table;
}

StartInfo startWith(int piece, int step)
{
	StartInfo info;
	info.mode = EStartMode::NEW_GAME;
	info.difficulty = static_cast<ui8>(piece);
	info.startingResources = static_cast<EStartingResources>(step);
	return info;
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

TEST(DifficultyChoices, RatingIsTheAverageAndMatchingPairsKeepTheirs)
{
	const std::array<int, LEVELS> old = {80, 100, 130, 160, 200};
	const auto rating = [](int piece, int step)
	{
		return difficultyChoices::ratingPercent(static_cast<EComputerPlay>(piece), static_cast<EStartingResources>(step));
	};
	for(int piece = 0; piece < LEVELS; ++piece)
	{
		EXPECT_EQ(rating(piece, piece), old[piece]);
		for(int step = 0; step < LEVELS; ++step)
			EXPECT_EQ(2 * rating(piece, step), old[piece] + old[step]);
	}
	EXPECT_EQ(rating(4, 2), 165);
	EXPECT_EQ(rating(4, 1), 150);
}

TEST(DifficultyChoices, HighScoresUseTheRating)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	HighScoreParameter param{};
	param.day = 40;
	param.townAmount = 5;
	HighScoreCalculation calculation;
	const std::array<double, LEVELS> old = {0.8, 1.0, 1.3, 1.6, 2.0};
	for(int level = 0; level < LEVELS; ++level)
	{
		param.difficulty = level;
		param.startingResources = static_cast<EStartingResources>(level);
		calculation.parameters = {param};
		const auto result = calculation.calculate();
		EXPECT_EQ(result.basic, 195);
		EXPECT_EQ(result.total, static_cast<int>(195.0 * old[level]));
	}
	param.difficulty = 4;
	param.startingResources = EStartingResources::AMPLE;
	calculation.parameters = {param};
	EXPECT_EQ(calculation.calculate().total, static_cast<int>(195.0 * 1.5));
}

TEST(DifficultyChoices, StartInfoKeepsBothChoices)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(int piece = 0; piece < LEVELS; ++piece)
		for(int step = 0; step < LEVELS; ++step)
		{
			auto source = startWith(piece, step);
			CMemorySerializer wire;
			source.serialize(wire.oser);
			StartInfo target;
			target.serialize(wire.iser);
			EXPECT_EQ(static_cast<int>(target.getComputerPlay()), piece);
			EXPECT_EQ(static_cast<int>(target.startingResources), step);
			const auto restart = source.copyForInitialization();
			EXPECT_EQ(static_cast<int>(restart->startingResources), step);
		}
}

TEST(DifficultyChoices, OlderFormatsHaveOneLevelForBoth)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(int piece = 0; piece < LEVELS; ++piece)
		for(int step = 0; step < LEVELS; ++step)
		{
			auto source = startWith(piece, step);
			CMemorySerializer older;
			older.oser.version = ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS;
			older.iser.version = ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS;
			if(piece != step)
			{
				EXPECT_THROW(source.serialize(older.oser), std::runtime_error);
				continue;
			}
			source.serialize(older.oser);
			auto target = startWith(2, 0);
			target.serialize(older.iser);
			EXPECT_EQ(static_cast<int>(target.getComputerPlay()), piece);
			EXPECT_EQ(static_cast<int>(target.startingResources), step);
		}
}

/// Parameters: chess piece and step, chosen independently.
class DifficultyWorldTest : public TinyMapGameTest, public ::testing::WithParamInterface<std::tuple<int, int>>
{
protected:
	int piece() const { return std::get<0>(GetParam()); }
	int step() const { return std::get<1>(GetParam()); }

	Services * gameServices() override { return LIBRARY; }

	void configurePlayer(PlayerSettings & settings) const override
	{
		settings.bonus = PlayerStartingBonus::RESOURCE; // Nothing in a map without towns.
		if(settings.color == COMPUTER)
			settings.connectedPlayerIDs.clear();
	}

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.difficulty = static_cast<ui8>(piece());
		info.startingResources = static_cast<EStartingResources>(step());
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

TEST_P(DifficultyWorldTest, ResourcesFollowTheStepAndObjectsThePiece)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto difference = [this](PlayerColor player, const ResourceSet & expected)
	{
		return gameState()->getPlayerState(player)->resources - expected;
	};
	EXPECT_FALSE(difference(HUMAN, humanAmounts()[step()]).nonZero());
	EXPECT_FALSE(difference(COMPUTER, computerAmounts()[step()]).nonZero());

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

TEST_P(DifficultyWorldTest, TheLavishStepAloneImpressesWanderingCreatures)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto respect = [this](PlayerColor player)
	{
		return findHeroByOwner(player)->valOfBonuses(BonusType::WANDERING_CREATURES_JOIN_BONUS);
	};
	EXPECT_EQ(respect(HUMAN), step() == 0 ? 1 : 0);
	EXPECT_EQ(respect(COMPUTER), 0);
}

TEST_P(DifficultyWorldTest, ExtraIncomeOfTheComputerFollowsTheStep)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	ResourceSet extra;
	extra[EGameResID::GOLD] = 7000;
	const std::array<int, LEVELS> percent = {-25, 0, 0, 25, 50};
	EXPECT_EQ(gameState()->getPlayerState(COMPUTER)->dailyResourceIncome(extra)[EGameResID::GOLD]
		- gameState()->getPlayerState(COMPUTER)->dailyResourceIncome(ResourceSet())[EGameResID::GOLD], 70 * percent[step()] + 7000);
	EXPECT_EQ(gameState()->getPlayerState(HUMAN)->dailyResourceIncome(extra)[EGameResID::GOLD]
		- gameState()->getPlayerState(HUMAN)->dailyResourceIncome(ResourceSet())[EGameResID::GOLD], 7000);
}

TEST_P(DifficultyWorldTest, ASavedMatchKeepsBothChoices)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(static_cast<int>(loaded.getStartInfo()->getComputerPlay()), piece());
	EXPECT_EQ(static_cast<int>(loaded.getStartInfo()->startingResources), step());
	EXPECT_EQ(static_cast<int>(loaded.getInitialStartInfo()->startingResources), step());
}

INSTANTIATE_TEST_SUITE_P(Pairs, DifficultyWorldTest, ::testing::Combine(::testing::Values(0, 1, 4), ::testing::Range(0, LEVELS)));
