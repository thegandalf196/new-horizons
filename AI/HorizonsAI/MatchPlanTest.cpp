/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "GuardForecast.h"
#include "DwellingGoal.h"
#include "MatchPlan.h"
#include "TownPlan.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "Strategy.h"
#include "SystemsFixture.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/StartInfo.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/tournament/Tournament.h"

class HorizonsMatchPlan : public horizonsSystems::Fixture
{
protected:
	std::optional<tournament::Request> request;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override { info.extraOptionsInfo.tournament = request; }

	void schedule(std::vector<int32_t> days, bool heroReturns = true)
	{
		request = tournament::Request();
		request->days = std::move(days);
		request->heroReturns = heroReturns;
	}

	/// Red's archers near a town with a garrison, blue far away.
	TinyH3M::TinyH3MBuilder guarded(uint16_t archers)
	{
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(72, false).playerActive(owner).playerActive(opponent)
			.hero({10, 10, 0}, HeroTypeID(0), owner).heroGarrison({{CreatureID::ARCHER, archers}})
			.town({18, 10, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL).townGarrison({{CreatureID::SKELETON, 150}})
			.hero({68, 68, 0}, HeroTypeID(1), opponent).heroGarrison({{CreatureID::ARCHER, 1}});
		return scenario;
	}
};

TEST_F(HorizonsMatchPlan, withoutTheModeEverythingIsWeighedAsUsual)
{
	const auto cb = play(realm());
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.match(), nullptr);
	EXPECT_EQ(strategy.acceptRatio(*cb, 1000), horizons::playLevel(EComputerPlay::KING).acceptRatio);
	EXPECT_EQ(strategy.weigh(Obj::MINE), 1);
	EXPECT_EQ(strategy.weigh(Obj::ARTIFACT), 1);
	EXPECT_EQ(strategy.troopLimit(), 6000);
}

TEST_F(HorizonsMatchPlan, thePlanCountsTheDaysAndGetsMoreCarefulWhenAhead)
{
	schedule({4, 8, 12}, false);
	const auto cb = play(realm());
	gameState()->day = 1;
	const auto even = horizons::MatchPlan::read(*cb);
	ASSERT_TRUE(even);
	EXPECT_EQ(even->daysToFight(), 3);
	EXPECT_EQ(even->daysToLastFight(), 11);
	EXPECT_TRUE(even->isRival(opponent));
	EXPECT_LT(even->payoff(28), 1);
	EXPECT_EQ(even->payoff(5), 1);
	gameState()->day = 4;
	gameState()->tournamentMatch->record({4, owner});
	const auto ahead = horizons::MatchPlan::read(*cb);
	ASSERT_TRUE(ahead);
	EXPECT_EQ(ahead->daysToFight(), 4);
	EXPECT_LT(ahead->acceptRatio(10000, false), even->acceptRatio(10000, false));
	EXPECT_GT(ahead->caution(), even->caution());
}

TEST_F(HorizonsMatchPlan, aGuardIsLimitedByWhatADefeatCosts)
{
	for(const bool returns : {false, true})
	{
		TearDown();
		SetUp();
		schedule({10, 20, 30}, returns);
		const auto cb = play(realm());
		const auto limit = [&](int day, double army)
		{
			gameState()->day = day;
			return horizons::MatchPlan::read(*cb)->acceptRatio(army, false);
		};
		if(returns)
		{
			EXPECT_DOUBLE_EQ(limit(1, 3000), 0.5) << "the army alone is at stake";
			EXPECT_DOUBLE_EQ(limit(2, 30000), 0.5);
			EXPECT_DOUBLE_EQ(limit(3, 30000), 0.4) << "seven days are left to make up for it";
			EXPECT_DOUBLE_EQ(limit(9, 3000), 0.4);
		}
		else
		{
			EXPECT_DOUBLE_EQ(limit(1, 4999), 0.4);
			EXPECT_DOUBLE_EQ(limit(9, 5000), 0.6);
		}
		EXPECT_DOUBLE_EQ(horizons::MatchPlan::read(*cb)->acceptRatio(3000, true), 0.7) << "the rival's hero decides the match";
	}
}

/// The band 20 to 49 is expected to be 35. Standing before the army, the hero learns the number first, as a person would.
TEST_F(HorizonsMatchPlan, theHeroCountsAnArmyBeforeItAttacks)
{
	for(const uint16_t skeletons : {uint16_t(20), uint16_t(49)})
	{
		SCOPED_TRACE(skeletons);
		TearDown();
		SetUp();
		schedule({20, 40, 60});
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(36, false).playerActive(owner).playerActive(opponent)
			.hero({10, 10, 0}, HeroTypeID(0), owner).heroGarrison({{CreatureID::ARCHER, 200}})
			.monster({16, 10, 0}, CreatureID::SKELETON, skeletons, 4)
			.hero({34, 34, 0}, HeroTypeID(1), opponent).heroGarrison({{CreatureID::ARCHER, 2000}});
		const auto cb = play(std::move(scenario));
		gameState()->day = 1;
		auto * hero = findHeroByOwner(owner);
		auto * army = findFirst<CGCreature>();
		ASSERT_TRUE(hero && army);
		const auto ratio = [&]() { return horizons::assessOpposition(*army, horizons::Attacker(*hero), *cb).expected / horizons::fieldPower(*hero); };
		// So that the middle of the band is just acceptable: 0.9 of the limit.
		for(int archers = 200; ratio() < 0.45 && archers > 3; --archers)
			hero->setStackCount(hero->Slots().begin()->first, archers);
		ASSERT_LT(ratio(), 0.5);
		const auto plan = [&]()
		{
			horizons::Strategy strategy;
			strategy.reconsider(*cb);
			return horizons::planAdventure(*cb, *hero, {}, strategy);
		};
		auto advance = plan();
		ASSERT_TRUE(advance);
		ASSERT_EQ(advance->objective.object, army->id);
		ASSERT_FALSE(advance->uncounted) << "from afar the band has to do";
		ASSERT_FALSE(advance->steps.empty());
		for(const auto & step : advance->steps)
			EXPECT_TRUE(cb->getGuardingCreatures(step, hero).empty()) << "it stops before the fight";
		map()->moveObject(hero->id, hero->convertFromVisitablePos(advance->steps.back()));
		advance = plan();
		ASSERT_TRUE(advance);
		EXPECT_EQ(advance->uncounted, army->id);
		EXPECT_TRUE(advance->steps.empty());
		army->inspectedBy.insert(owner);
		advance = plan();
		const bool attacks = advance && advance->objective.object == army->id;
		EXPECT_EQ(attacks, skeletons == 20);
		if(attacks)
			EXPECT_FALSE(advance->steps.empty());
	}
}

/// The same garrison, once in an ordinary match and once where the match is lost with the hero.
TEST_F(HorizonsMatchPlan, aCloseFightIsRefusedWhereTheHeroIsTheMatch)
{
	schedule({20, 40, 60});
	const auto cb = play(guarded(300));
	gameState()->day = 1;
	auto * hero = findHeroByOwner(owner);
	const auto * prize = findFirst<CGTownInstance>();
	const auto ratio = [&]() { return horizons::assessOpposition(*prize, horizons::Attacker(*hero), *cb).expected / horizons::fieldPower(*hero); };
	const auto attacks = [&]()
	{
		horizons::Strategy strategy;
		strategy.reconsider(*cb);
		const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
		return advance && advance->objective.object == prize->id;
	};
	// The garrison is known by its band alone, so the hero's army is what changes.
	for(int archers = 300; ratio() < 0.65 && archers > 20; archers -= archers / 12)
		hero->setStackCount(hero->Slots().begin()->first, archers);
	ASSERT_GE(ratio(), 0.65);
	ASSERT_LT(ratio(), 1);
	EXPECT_FALSE(attacks());
	gameState()->tournamentMatch.reset();
	EXPECT_TRUE(attacks());
}

TEST_F(HorizonsMatchPlan, theHeroFetchesItsTroopsInTimeForTheFight)
{
	schedule({12, 24, 36});
	const auto cb = play(realm());
	const auto * hero = findHeroByOwner(owner);
	auto * depot = expectAt<CGTownInstance>({50, 10, 0});
	{
		gameState()->day = 1;
		horizons::Strategy strategy;
		strategy.reconsider(*cb);
		const auto stop = strategy.match()->muster(*cb, *hero, strategy);
		ASSERT_TRUE(stop) << "more troops than it leads are worth the way at once";
		EXPECT_EQ(stop->town, depot);
	}
	depot->setStackCount(depot->Slots().begin()->first, 10);
	std::set<int> days;
	for(int day = 1; day < 12; ++day)
	{
		gameState()->day = day;
		horizons::Strategy strategy;
		strategy.reconsider(*cb);
		if(const auto stop = strategy.match()->muster(*cb, *hero, strategy); stop && stop->town == depot)
			days.insert(day);
	}
	ASSERT_FALSE(days.empty());
	gameState()->day = *days.begin() - 2;
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_FALSE(strategy.match()->muster(*cb, *hero, strategy, hero->visitablePos())) << "an errand at its feet costs nothing";
	EXPECT_TRUE(strategy.match()->muster(*cb, *hero, strategy, int3(12, 60, 0))) << "it would come back from there too late";
	EXPECT_FALSE(days.contains(1)) << "there is time for other things";
	EXPECT_FALSE(days.contains(11)) << "it would come too late";
}

/// A dwelling that can stand before the fight is saved for: nothing else may spend what it needs.
TEST_F(HorizonsMatchPlan, theTownsSaveForADwellingInTimeForTheFight)
{
	schedule({14, 28, 42});
	const auto cb = play(realm());
	auto & treasury = gameState()->getPlayerState(owner)->resources;
	for(const auto resource : {GameResID::WOOD, GameResID::ORE, GameResID::MERCURY, GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS})
		treasury[resource] = 30;
	treasury[GameResID::GOLD] = 30000;
	const auto goalOn = [&](int day)
	{
		gameState()->day = day;
		horizons::TownLedger ledger;
		return horizons::dwellingGoal(*cb, ledger, 0);
	};
	const auto goal = goalOn(1);
	ASSERT_TRUE(goal);
	EXPECT_TRUE(goal->includes(*goal->town, goal->dwelling));
	EXPECT_FALSE(goal->town->hasBuilt(goal->dwelling));
	EXPECT_GE(goal->days + 1, static_cast<int>(goal->steps.size())) << "a town builds once a day";
	EXPECT_LE(goal->days, 11) << "the hero still has to fetch the creatures";
	EXPECT_FALSE(goalOn(13)) << "too late for this fight";
	gameState()->getStartInfo()->savedBeforeChoices = false; // such a match plays at full ability
	gameState()->getStartInfo()->difficulty = static_cast<ui8>(EComputerPlay::PAWN);
	EXPECT_FALSE(goalOn(1)) << "the Pawn builds what it can pay today";
	gameState()->getStartInfo()->difficulty = static_cast<ui8>(EComputerPlay::KING);
	gameState()->tournamentMatch.reset();
	EXPECT_FALSE(goalOn(1)) << "only a fight on a fixed day sets a date";
}
