/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "GuardForecast.h"
#include "MatchPlan.h"
#include "RewardRows.h"
#include "Strategy.h"
#include "SystemsFixture.h"
#include "../../lib/StartInfo.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/tournament/Tournament.h"

class HorizonsMatchPlan : public horizonsSystems::Fixture
{
protected:
	std::optional<tournament::Request> request;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override { info.extraOptionsInfo.tournament = request; }

	void schedule(std::vector<int32_t> days)
	{
		request = tournament::Request();
		request->days = std::move(days);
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
	EXPECT_EQ(strategy.acceptRatio(), horizons::adventureSettings().fights.acceptRatio);
	EXPECT_EQ(strategy.weigh(Obj::MINE), 1);
	EXPECT_EQ(strategy.weigh(Obj::ARTIFACT), 1);
	EXPECT_EQ(strategy.troopLimit(), 6000);
}

TEST_F(HorizonsMatchPlan, thePlanCountsTheDaysAndGetsMoreCarefulWhenAhead)
{
	schedule({4, 8, 12});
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
	EXPECT_LT(ahead->acceptRatio(false), even->acceptRatio(false));
	EXPECT_GT(ahead->caution(), even->caution());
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
