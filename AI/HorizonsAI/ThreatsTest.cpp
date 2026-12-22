/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "GuardForecast.h"
#include "RewardRows.h"
#include "Regions.h"
#include "Strategy.h"
#include "Threats.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"

namespace
{
using horizons::KnownMap;
const PlayerColor red(0), blue(1);

bool reaches(const std::vector<int> & costs, const KnownMap & map, int x, int y)
{
	return costs[map.index(int3(x, y, 0))] != horizons::beyondReach;
}

class HorizonsThreats : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }

	/// Red with 20 archers at (10,10), blue with the given army four tiles away, and nothing to collect.
	TinyH3M::TinyH3MBuilder meeting(int enemies)
	{
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(72, false).playerActive(red).playerActive(blue)
			.hero({10, 10, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 20}})
			.hero({14, 10, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, static_cast<uint16_t>(enemies)}});
		return scenario;
	}
};
}

TEST(HorizonsMarch, anArmyWalksADaysAllowanceAroundWallsAndStopsAtGuards)
{
	KnownMap map(int3(40, 5, 1), KnownMap::Tile::OPEN);
	const auto open = horizons::marchCosts(map, int3(0, 2, 0), 200);
	EXPECT_TRUE(reaches(open, map, 20, 2)) << "twenty plain steps";
	EXPECT_FALSE(reaches(open, map, 21, 2));
	map.blockers.push_back({ObjectInstanceID(3), {int3(10, 0, 0), int3(10, 1, 0), int3(10, 2, 0), int3(10, 3, 0), int3(10, 4, 0)}});
	const auto guarded = horizons::marchCosts(map, int3(0, 2, 0), 200);
	EXPECT_TRUE(reaches(guarded, map, 9, 2));
	EXPECT_FALSE(reaches(guarded, map, 11, 2));
}

TEST(HorizonsMarch, landInTheFogIsNotCrossed)
{
	KnownMap map(int3(10, 1, 1), KnownMap::Tile::OPEN);
	map.tiles[map.index(int3(5, 0, 0))] = KnownMap::Tile::HIDDEN;
	const auto reach = horizons::marchCosts(map, int3(0, 0, 0), 200);
	EXPECT_TRUE(reaches(reach, map, 4, 0));
	EXPECT_FALSE(reaches(reach, map, 6, 0));
}

TEST_F(HorizonsThreats, aHeroNextToAStrongerArmyWalksOutOfItsReach)
{
	startWithMap(meeting(400));
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(2000);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const double power = horizons::fieldPower(*hero);
	ASSERT_NE(strategy.threats().endangers(*cb, hero->visitablePos(), power), nullptr);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(strategy.threats().endangers(*cb, advance->objective.tile, power), nullptr);
}

TEST_F(HorizonsThreats, aHeroInReachStillCollectsWhatDoesNotStopItFromLeaving)
{
	startWithMap(meeting(400).resource({12, 10, 0}, GameResID::GOLD, 10));
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(2000);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object, findObjectAt({12, 10, 0})->id);
}

TEST_F(HorizonsThreats, aCorneredHeroGoesOnWithItsObjective)
{
	startWithMap(meeting(400).resource({8, 10, 0}, GameResID::GOLD, 10));
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(20); // Enough for the gold, not for leaving the enemy's reach.
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object, findObjectAt({8, 10, 0})->id);
}

TEST_F(HorizonsThreats, aCorneredHeroDoesNotWalkTowardsTheEnemyForAReward)
{
	startWithMap(meeting(400).resource({12, 10, 0}, GameResID::GOLD, 10));
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(20); // Enough for the gold, not for leaving the enemy's reach.
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_LT(advance->objective.tile.x, 10);
}

TEST_F(HorizonsThreats, aHeroThatCannotGetAwayGoesIntoATownThatHoldsWithIt)
{
	startWithMap(meeting(60).town({8, 10, 0}, FactionID::CASTLE, red).townGarrison({{CreatureID::ARCHER, 45}}));
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(60);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object, findFirst<CGTownInstance>()->id);
}

TEST_F(HorizonsThreats, aWeakerEnemyChangesNothing)
{
	startWithMap(meeting(2));
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(2000);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.threats().endangers(*cb, hero->visitablePos(), horizons::fieldPower(*hero)), nullptr);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object, findObjectAt({14, 10, 0})->id) << "it is prey, not a menace";
}

TEST_F(HorizonsThreats, anEnemyInTheFogChangesNothing)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.hero({10, 10, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 20}})
		.hero({24, 10, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, 400}});
	startWithMap(std::move(scenario));
	auto * hero = findHeroAt({10, 10, 0});
	const auto cb = makeCallback(red);
	ASSERT_FALSE(cb->isVisible(int3(24, 10, 0)));
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.threats().endangers(*cb, hero->visitablePos(), 1), nullptr);
	EXPECT_TRUE(strategy.threats().invasions().empty());
}

TEST_F(HorizonsThreats, theNearestSufficientArmyIsCalledToAThreatenedTown)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.town({20, 20, 0}, FactionID::CASTLE, red).townGarrison({})
		.town({60, 60, 0}, FactionID::CASTLE, red).townGarrison({})
		.hero({18, 24, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 2}})
		.hero({14, 26, 0}, HeroTypeID(2), red).heroGarrison({{CreatureID::ARCHER, 300}})
		.hero({28, 20, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, 60}});
	startWithMap(std::move(scenario));
	revealMap(red);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto & invasions = strategy.threats().invasions();
	ASSERT_EQ(invasions.size(), 1u) << "the distant town is out of reach";
	EXPECT_EQ(invasions.begin()->second.defender, findHeroAt({14, 26, 0})->id) << "the nearer hero is too weak to help";
	const auto need = std::ranges::find(strategy.goals(), horizons::Goal::Kind::HOLD_TOWN, &horizons::Goal::kind);
	ASSERT_NE(need, strategy.goals().end());
	EXPECT_EQ(need->status, horizons::Goal::Status::ACCEPTED);
}

/// Red's only town stands empty at (20,20) with one weak hero beside it, and a much stronger blue
/// army is walking towards it. It needs two days, so nothing is in its reach next turn.
TEST_F(HorizonsThreats, theLastTownIsNeverLeftWhileAnEnemyInSightCanReachIt)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.town({20, 20, 0}, FactionID::CASTLE, red).townGarrison({})
		.hero({20, 20, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 5}})
		.hero({50, 20, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, 200}})
		.resource({17, 26, 0}, GameResID::GOLD, 2000);
	startWithMap(std::move(scenario));
	revealMap(red);
	auto * hero = findHeroByOwner(red);
	auto * town = findFirst<CGTownInstance>();
	if(!town->getVisitingHero()) town->setVisitingHero(hero);
	hero->setMovementPoints(2000);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.threats().endangers(*cb, int3(17, 26, 0), 1), nullptr) << "the enemy is more than a day away";
	const auto & invasions = strategy.threats().invasions();
	ASSERT_EQ(invasions.count(town->id), 1u);
	EXPECT_EQ(invasions.at(town->id).defender, hero->id) << "too weak to hold it, but the only one there is";
	EXPECT_FALSE(horizons::planAdventure(*cb, *hero, {}, strategy)) << "it stays, whatever lies outside";
}

TEST_F(HorizonsThreats, theLastTownCallsItsHeroBack)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.town({20, 20, 0}, FactionID::CASTLE, red).townGarrison({})
		.hero({12, 24, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 5}})
		.hero({50, 20, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, 200}})
		.resource({10, 24, 0}, GameResID::GOLD, 1000);
	startWithMap(std::move(scenario));
	revealMap(red);
	auto * hero = findHeroByOwner(red);
	hero->setMovementPoints(2000);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object, findFirst<CGTownInstance>()->id);
}

TEST_F(HorizonsThreats, experienceDoesNotMakeACloseFightAcceptable)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red)
		.hero({10, 10, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 30}})
		.monster({12, 10, 0}, CreatureID::ARCHER, 28);
	startWithMap(std::move(scenario));
	revealMap(red);
	auto * hero = findHeroByOwner(red);
	hero->setMovementPoints(2000);
	const auto cb = makeCallback(red);
	const auto advance = horizons::planAdventure(*cb, *hero, {});
	EXPECT_TRUE(!advance || advance->objective.object != findObjectAt({12, 10, 0})->id);
}

/// Elementals beat armies their AI value says they should lose to, so the forecast raises them.
TEST_F(HorizonsThreats, aGuardThatFightsAboveItsValueIsForecastStronger)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red)
		.hero({10, 10, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 30}})
		.monster({12, 10, 0}, CreatureID(114), 12).monster({14, 10, 0}, CreatureID::ARCHER, 12);
	startWithMap(std::move(scenario));
	revealMap(red);
	const auto * hero = findHeroByOwner(red);
	const auto cb = makeCallback(red);
	const auto strength = [&](const int3 & place, CreatureID creature)
	{
		const auto forecast = horizons::assessOpposition(*findObjectAt(place), *hero, *cb);
		return forecast.expected / creature.toCreature()->getAIValue() / CCreature::estimateCreatureCount(3);
	};
	EXPECT_NEAR(strength({14, 10, 0}, CreatureID::ARCHER), horizons::adventureSettings().strengthOf(CreatureID::ARCHER), 0.01);
	EXPECT_LT(strength({14, 10, 0}, CreatureID::ARCHER), 1.01) << "shooters alone are no better than their value";
	EXPECT_GT(strength({12, 10, 0}, CreatureID(114)), 1.5);
}
