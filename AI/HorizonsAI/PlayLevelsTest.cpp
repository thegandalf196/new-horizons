/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "GuardForecast.h"
#include "Strategy.h"
#include "SystemsFixture.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CAdventureAI.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/json/JsonUtils.h"

using horizons::PlayLevel;

namespace
{
JsonNode shippedLevels() { return JsonNode(JsonPath::builtin("config/ai/horizons/play")); }
bool validLevels(const JsonNode & levels) { return JsonUtils::validate(levels, "vcmi:horizonsPlayLevels", "test"); }
}

/// Existing measurements and the other pieces are all relative to these numbers.
TEST(HorizonsPlayLevels, theKingPlaysAtFullAbility)
{
	const PlayLevel & king = horizons::playLevel(EComputerPlay::KING);
	EXPECT_EQ(king.heroTargets, (std::map<int,int>{{1, 3}, {7, 4}, {14, 5}}));
	EXPECT_EQ(king.heroesPerTown, 1);
	EXPECT_EQ(king.secondArmy, 0.6);
	EXPECT_EQ(king.routeDays, 5);
	EXPECT_EQ(king.followUps, 8);
	EXPECT_EQ(king.hallDays, 5);
	EXPECT_EQ(king.caravanDays, 5);
	EXPECT_EQ(king.acceptRatio, 1);
	EXPECT_EQ(king.playerRatio, 1);
	EXPECT_EQ(king.attackDays, 7);
	EXPECT_EQ(king.lossShare, 0.41);
	EXPECT_EQ(king.tournamentGuardRatio, 0.6);
	EXPECT_EQ(king.tournamentRivalRatio, 0.7);
	EXPECT_EQ(king.dwellingDays, 14);
	EXPECT_TRUE(king.tradesAhead);
	EXPECT_EQ(king.urgentShare, 0.5);
	EXPECT_EQ(king.exposure, 0.6);
	EXPECT_TRUE(king.waits);
	EXPECT_TRUE(king.blocksShooters);
	EXPECT_EQ(king.heroActionShare, 0);
}

TEST(HorizonsPlayLevels, noPieceDoesMoreThanTheOneAboveIt)
{
	for(int number = 0; number < static_cast<int>(EComputerPlay::KING); ++number)
	{
		const PlayLevel & lower = horizons::playLevel(static_cast<EComputerPlay>(number));
		const PlayLevel & higher = horizons::playLevel(static_cast<EComputerPlay>(number + 1));
		SCOPED_TRACE(difficultyChoices::key(static_cast<EComputerPlay>(number)));
		for(const int day : {1, 7, 14, 28})
			for(const int towns : {1, 3})
				EXPECT_LE(lower.heroTarget(day, towns), higher.heroTarget(day, towns));
		EXPECT_LE(lower.routeDays, higher.routeDays);
		EXPECT_LE(lower.followUps, higher.followUps);
		EXPECT_LE(lower.hallDays, higher.hallDays);
		EXPECT_LE(lower.caravanDays, higher.caravanDays);
		EXPECT_LE(lower.acceptRatio, higher.acceptRatio);
		EXPECT_LE(lower.playerRatio, higher.playerRatio);
		EXPECT_LE(lower.attackDays, higher.attackDays);
		EXPECT_LE(lower.tournamentGuardRatio, higher.tournamentGuardRatio);
		EXPECT_LE(lower.tournamentRivalRatio, higher.tournamentRivalRatio);
		EXPECT_LE(lower.dwellingDays, higher.dwellingDays);
		EXPECT_LE(lower.tradesAhead, higher.tradesAhead);
		EXPECT_GE(lower.urgentShare, higher.urgentShare);
		EXPECT_LE(lower.exposure, higher.exposure);
		EXPECT_LE(lower.waits, higher.waits);
		EXPECT_LE(lower.blocksShooters, higher.blocksShooters);
		EXPECT_GE(lower.heroActionShare, higher.heroActionShare);
		// 0 means that there is never a second army.
		EXPECT_TRUE(lower.secondArmy == 0 || (higher.secondArmy > 0 && lower.secondArmy >= higher.secondArmy));
	}
}

TEST(HorizonsPlayLevels, aLowerPieceNamesOnlyWhatItDoesOtherwise)
{
	JsonNode levels = shippedLevels();
	ASSERT_TRUE(validLevels(levels));
	levels["rook"].clear();
	levels["rook"]["routeDays"].Integer() = 2;
	EXPECT_TRUE(validLevels(levels));
	const PlayLevel rook = horizons::readPlayLevel(levels, EComputerPlay::ROOK);
	EXPECT_EQ(rook.routeDays, 2);
	EXPECT_EQ(rook.heroTargets, horizons::playLevel(EComputerPlay::KING).heroTargets);
	EXPECT_EQ(rook.acceptRatio, horizons::playLevel(EComputerPlay::KING).acceptRatio);
	EXPECT_EQ(horizons::readPlayLevel(levels, EComputerPlay::KING).routeDays, 5);
}

TEST(HorizonsPlayLevels, theSchemaWantsAWholeKingAndKnownNames)
{
	JsonNode incomplete = shippedLevels();
	incomplete["king"].Struct().erase("exposure");
	EXPECT_FALSE(validLevels(incomplete));
	JsonNode unknown = shippedLevels();
	unknown["pawn"]["blunders"].Float() = 0.1;
	EXPECT_FALSE(validLevels(unknown));
}

class HorizonsPlayLevelGame : public horizonsSystems::Fixture
{
protected:
	/// Red's archers near a guarded town of blue's.
	std::shared_ptr<CCallback> playAs(EComputerPlay piece)
	{
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(72, false).playerActive(owner).playerActive(opponent)
			.hero({10, 10, 0}, HeroTypeID(0), owner).heroGarrison({{CreatureID::ARCHER, 300}})
			.town({18, 10, 0}, FactionID::CASTLE, opponent).townGarrison({{CreatureID::SKELETON, 150}})
			.hero({68, 68, 0}, HeroTypeID(1), opponent).heroGarrison({{CreatureID::ARCHER, 1}});
		startWithMap(std::move(scenario), static_cast<EMapDifficulty>(piece));
		revealMap(owner);
		return makeCallback(owner);
	}

	bool attacks(CCallback & cb)
	{
		horizons::Strategy strategy;
		strategy.reconsider(cb);
		const auto advance = horizons::planAdventure(cb, *findHeroByOwner(owner), {}, strategy);
		return advance && advance->objective.object == findFirst<CGTownInstance>()->id;
	}
};

/// The same army before the same town: the King takes it, the Pawn wants a safer fight.
TEST_F(HorizonsPlayLevelGame, aPawnLeavesATownThatAKingAttacks)
{
	const auto cb = playAs(EComputerPlay::PAWN);
	auto * hero = findHeroByOwner(owner);
	const auto ratio = [&]() { return horizons::assessOpposition(*findFirst<CGTownInstance>(), horizons::Attacker(*hero), *cb).expected / horizons::fieldPower(*hero); };
	for(int archers = 300; ratio() < 0.55 && archers > 20; archers -= archers / 12)
		hero->setStackCount(hero->Slots().begin()->first, archers);
	ASSERT_GE(ratio(), 0.55);
	ASSERT_LT(ratio(), 0.8);
	EXPECT_FALSE(attacks(*cb));
	gameState()->getStartInfo()->difficulty = static_cast<ui8>(EComputerPlay::KING);
	EXPECT_TRUE(attacks(*cb));
	gameState()->getStartInfo()->difficulty = static_cast<ui8>(EComputerPlay::PAWN);
	gameState()->getStartInfo()->savedBeforeChoices = true;
	EXPECT_TRUE(attacks(*cb)) << "a match from before the pieces plays on at full ability";
}

TEST_F(HorizonsPlayLevelGame, theBattleControllerIsToldThePiece)
{
	const auto cb = playAs(EComputerPlay::KNIGHT);
	const auto controller = std::dynamic_pointer_cast<CAdventureAI>(AIFactory::createAdventureAI("HorizonsAI"));
	ASSERT_TRUE(controller);
	controller->initGameInterface(nullptr, cb);
	EXPECT_EQ(controller->battlePreferences().play, EComputerPlay::KNIGHT);
	EXPECT_EQ(AutocombatPreferences().play, EComputerPlay::KING) << "wandering creatures and a human's automatic combat";
}
