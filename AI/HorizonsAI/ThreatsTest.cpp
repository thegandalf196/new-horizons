/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "GuardForecast.h"
#include "RewardRows.h"
#include "Regions.h"
#include "Retreat.h"
#include "RouteBook.h"
#include "Strategy.h"
#include "Threats.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../CommandEnhancementChoice.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/TerrainHandler.h"
#include "../../lib/battle/ShooterRule.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/faction/CFaction.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/TerrainTile.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/CPathfinder.h"
#include "../../lib/pathfinder/PathfinderOptions.h"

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

TEST(HorizonsMarch, foreignGroundCostsMoreAndARoadLess)
{
	KnownMap map(int3(40, 1, 1), KnownMap::Tile::OPEN);
	std::ranges::fill(map.terrain, TerrainId(ETerrainId::SWAMP));
	std::vector<bool> home(16, false);
	EXPECT_EQ(horizons::marchCosts(map, int3(0, 0, 0), 200, home)[10], 140);
	std::fill(map.road.begin(), map.road.end(), true);
	EXPECT_EQ(horizons::marchCosts(map, int3(0, 0, 0), 200, home)[10], 100);
	std::fill(map.road.begin(), map.road.end(), false);
	home[ETerrainId::SWAMP] = true;
	EXPECT_EQ(horizons::marchCosts(map, int3(0, 0, 0), 200, home)[10], 100);
	std::ranges::fill(map.terrain, TerrainId(ETerrainId::SAND));
	EXPECT_EQ(horizons::marchCosts(map, int3(0, 0, 0), 200, home)[10], 180);
}

TEST(HorizonsMarch, landInTheFogIsNotCrossed)
{
	KnownMap map(int3(10, 1, 1), KnownMap::Tile::OPEN);
	map.tiles[map.index(int3(5, 0, 0))] = KnownMap::Tile::HIDDEN;
	const auto reach = horizons::marchCosts(map, int3(0, 0, 0), 200);
	EXPECT_TRUE(reaches(reach, map, 4, 0));
	EXPECT_FALSE(reaches(reach, map, 6, 0));
}

TEST(HorizonsMarch, theShoreIsReachedFromBothSidesButNotCrossed)
{
	KnownMap map(int3(12, 1, 1), KnownMap::Tile::OPEN);
	for(int x = 5; x < 12; ++x)
		map.tiles[map.index(int3(x, 0, 0))] = KnownMap::Tile::WATER;
	const auto walker = horizons::marchCosts(map, int3(0, 0, 0), 200);
	EXPECT_TRUE(reaches(walker, map, 5, 0)) << "a boat beside the shore";
	EXPECT_FALSE(reaches(walker, map, 6, 0));
	const auto sailor = horizons::marchCosts(map, int3(11, 0, 0), 200);
	EXPECT_TRUE(reaches(sailor, map, 5, 0));
	EXPECT_TRUE(reaches(sailor, map, 4, 0)) << "an army beside the water";
	EXPECT_FALSE(reaches(sailor, map, 3, 0));
}

TEST_F(HorizonsThreats, anEnemyPaysForTheGroundWhatTheGameTakesFromIt)
{
	startWithMap(meeting(400));
	revealMap(red);
	const auto cb = makeCallback(red);
	const auto * enemy = findHeroAt({14, 10, 0});
	InfoAboutHero shown;
	ASSERT_TRUE(cb->getHeroInfo(enemy, shown));
	const auto home = horizons::homeGround(enemy->getHeroClass()->faction.toFaction(), shown.army);
	const auto troops = horizons::homeGround(nullptr, shown.army);
	for(const auto & terrain : LIBRARY->terrainTypeHandler->objects)
	{
		EXPECT_EQ(home.at(terrain->getId().getNum()), enemy->hasNewHorizonsTerrainAffinity(terrain->getId())) << terrain->getJsonKey();
		EXPECT_EQ(troops.at(terrain->getId().getNum()), LIBRARY->creh->objects[CreatureID::ARCHER]->getFactionID().toFaction()->isNativeTerrain(terrain->getId()));
	}
	// Knights and archers are at home on grass. A day takes them 20 tiles there, 14 over foreign ground and 11 through sand.
	const double weak = 1;
	const auto reach = [&](TerrainId ground)
	{
		for(int x = 0; x < 72; ++x)
			for(int y = 0; y < 72; ++y)
				map()->getTile(int3(x, y, 0)).terrainType = ground;
		horizons::Strategy strategy;
		strategy.reconsider(*cb);
		int furthest = 0;
		while(strategy.threats().endangers(*cb, enemy->visitablePos() + int3(1 + furthest, 0, 0), weak))
			++furthest;
		return furthest;
	};
	EXPECT_EQ(reach(ETerrainId::GRASS), 20);
	EXPECT_EQ(reach(ETerrainId::SWAMP), 14);
	EXPECT_EQ(reach(ETerrainId::SAND), 11);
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
TEST_F(HorizonsThreats, theLastTownIsLeftOnlyUntilTheEveningWhileAnEnemyInSightCanReachIt)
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
	hero->setMovementPoints(100);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.threats().endangers(*cb, int3(17, 26, 0), 1), nullptr) << "the enemy is more than a day away";
	const auto & invasions = strategy.threats().invasions();
	ASSERT_EQ(invasions.count(town->id), 1u);
	EXPECT_EQ(invasions.at(town->id).defender, hero->id) << "too weak to hold it, but the only one there is";
	EXPECT_FALSE(horizons::planAdventure(*cb, *hero, {}, strategy)) << "it would be away over night";
	hero->setMovementPoints(2000);
	strategy.forgetRoutes();
	const auto errand = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(errand) << "it is back by the evening";
	EXPECT_EQ(errand->objective.object, findObjectAt({17, 26, 0})->id);
}

TEST_F(HorizonsThreats, routesOutliveATownsCommandUnlessItChangedTheHeroOrTheMap)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.town({20, 20, 0}, FactionID::CASTLE, red).townGarrison({})
		.hero({12, 24, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 5}})
		.hero({30, 24, 0}, HeroTypeID(1), red).heroGarrison({{CreatureID::ARCHER, 5}})
		.hero({50, 20, 0}, HeroTypeID(2), blue).heroGarrison({{CreatureID::ARCHER, 200}});
	startWithMap(std::move(scenario));
	revealMap(red);
	auto * walker = findHeroAt({12, 24, 0});
	auto * other = findHeroAt({30, 24, 0});
	ASSERT_TRUE(walker && other);
	walker->setMovementPoints(1000);
	const auto cb = makeCallback(red);
	horizons::RouteBook book;
	const auto left = [&] { return book.of(*cb, *walker).getPathInfo(walker->visitablePos() + int3(1, 0, 0))->moveRemains; };
	const int first = left();
	// The page is told from a new one by what it says: this hero has more movement than its page knows of.
	walker->setMovementPoints(500);
	EXPECT_EQ(left(), first) << "asked again within one decision";
	book.recheck(*cb);
	EXPECT_LT(left(), first) << "its movement changed";
	const auto * page = book.of(*cb, *walker).getPathInfo(walker->visitablePos());
	book.recheck(*cb);
	EXPECT_EQ(book.of(*cb, *walker).getPathInfo(walker->visitablePos()), page) << "nothing changed";
	const auto * stands = &book.of(*cb, *other);
	walker->setStackCount(SlotID(0), 7);
	book.recheck(*cb);
	EXPECT_EQ(&book.of(*cb, *other), stands) << "the other hero's army is no concern of this one's";
	other->setMovementPoints(100);
	book.recheck(*cb);
	EXPECT_EQ(book.of(*cb, *other).getPathInfo(other->visitablePos())->moveRemains, 100);
	// A page made before the ground turned to swamp does not know of it until the team learned something.
	const int kept = left();
	map()->getTile(walker->visitablePos() + int3(1, 0, 0)).terrainType = TerrainId::SWAMP;
	map()->getTile(walker->visitablePos()).terrainType = TerrainId::SWAMP;
	book.recheck(*cb);
	EXPECT_EQ(left(), kept) << "the team learned nothing";
	gameState()->sightWatch.start(*gameState(), SightWatch::Stage::COUNT);
	gameState()->rememberedObjects.start(*gameState());
	book.recheck(*cb);
	EXPECT_NE(left(), kept) << "the team remembers something else";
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

/// Hydras beat armies their AI value says they should lose to, so the forecast raises them.
TEST_F(HorizonsThreats, aGuardThatFightsAboveItsValueIsForecastStronger)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red)
		.hero({10, 10, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 30}})
		.monster({12, 10, 0}, CreatureID(110), 12).monster({14, 10, 0}, CreatureID::ARCHER, 12);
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
	EXPECT_LT(strength({14, 10, 0}, CreatureID::ARCHER), 1.1) << "shooters alone are no better than their value";
	EXPECT_GT(strength({12, 10, 0}, CreatureID(110)), 1.5);
}

/// Under Jabarkas Orcs strike in melee and keep only the ammunition of their kind.
TEST_F(HorizonsThreats, orcsThatMayNotShootAreNoShooters)
{
	for(const auto * name : {"core:jabarkas", "core:cragHack"})
	{
		SCOPED_TRACE(name);
		TearDown();
		SetUp();
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(36, false).playerActive(red)
			.hero({10, 10, 0}, HeroTypeID(HeroTypeID::decode(name)), red).heroGarrison({{CreatureID(88), 10}});
		startWithMap(std::move(scenario));
		const auto * hero = findHeroByOwner(red);
		ASSERT_TRUE(hero);
		const bool shooters = std::string(name) == "core:cragHack";
		EXPECT_EQ(battle::shoots(*hero->Slots().begin()->second), shooters);
		EXPECT_EQ(horizons::Attacker(*hero).profile().volleyDamage > 0, shooters);

		// One more Initiative suits shooters, two more Speed suit troops that must close in.
		newHorizonsHeroes::CommandEnhancementOffer offer;
		offer.hero = hero->id;
		offer.player = red;
		offer.recipient = newHorizonsHeroes::CommandRecipient::CORE_BLOCK;
		for(size_t i = 0; i < offer.options.size(); ++i)
			offer.options[i] = {static_cast<newHorizonsHeroes::CommandEnhancement>(i), 0};
		offer.options[0].contribution = 1;
		offer.options[1].contribution = 2;
		EXPECT_EQ(commandAI::chooseEnhancement(offer, *hero), shooters ? 0 : 1);
	}
}

/// The general terms tell a hard guard from an easy one.
TEST_F(HorizonsThreats, statisticsAndAbilitiesMakeAGuardStrongerThanItsValue)
{
	const auto & settings = horizons::adventureSettings();
	const auto ofType = [&](CreatureID creature) { return settings.strengthOf(creature); };
	EXPECT_NEAR(ofType(CreatureID(110)), 2.39, 0.03) << "a Hydra strikes everyone beside it unanswered";
	EXPECT_LT(ofType(CreatureID::IMP), 1);
	EXPECT_GT(ofType(CreatureID(96)), 1.5) << "a Behemoth needs no entry of its own";
}

/// The figures were fitted outside the game. These creatures go by other names there than in the original
/// tables, so a figure that lands on the wrong one shows here.
TEST_F(HorizonsThreats, theFittedFiguresReachTheCreaturesTheyWereFittedFor)
{
	const auto & settings = horizons::adventureSettings();
	EXPECT_NEAR(settings.strengthOf(CreatureID(32)), 1.31, 0.02) << "Stone Golem";
	EXPECT_NEAR(settings.strengthOf(CreatureID(33)), 0.96, 0.02) << "Iron Golem";
	EXPECT_NEAR(settings.strengthOf(CreatureID(87)), 0.80, 0.02) << "Wolf Raider";
	EXPECT_NEAR(settings.strengthOf(CreatureID(94)), 2.14, 0.02) << "Cyclops, which too few fights are known of";
}

TEST_F(HorizonsThreats, anArmyWithoutAChanceFleesAndACloseOneFightsOn)
{
	const double ratio = horizons::adventureSettings().safety.fleeRatio;
	const int level = horizons::adventureSettings().safety.fleeLevel;
	EXPECT_TRUE(horizons::hopeless(0.9 * ratio * 1000, 1000, level));
	EXPECT_FALSE(horizons::hopeless(1.1 * ratio * 1000, 1000, level));
	EXPECT_FALSE(horizons::hopeless(1, 1000, level - 1));
}

/// Blue needs two days to the reward: near enough for a hero whose army is no match for anybody, not for the main one.
TEST_F(HorizonsThreats, secondariesKeepTwoDaysAwayWhereTheMainArmyKeepsOne)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.hero({5, 60, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 20}})
		.hero({5, 5, 0}, HeroTypeID(2), red).heroGarrison({{CreatureID::ARCHER, 1}})
		.hero({37, 5, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, 400}});
	startWithMap(std::move(scenario));
	revealMap(red);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto * scout = findHeroAt({5, 5, 0});
	const auto * leader = findHeroAt({5, 60, 0});
	EXPECT_GT(strategy.caution(*scout), strategy.caution(*leader));
	const int3 between(8, 5, 0);
	EXPECT_NE(strategy.threats().endangers(*cb, between, 1, strategy.caution(*scout)), nullptr);
	EXPECT_EQ(strategy.threats().endangers(*cb, between, 1, strategy.caution(*leader)), nullptr);
}

/// Blue's army has gone far away, but it may come back out of its town. Only heroes that keep two days off mind that.
TEST_F(HorizonsThreats, theLandAroundAnEnemyTownBelongsToItsStrongestArmy)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.hero({10, 10, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 20}})
		.town({20, 10, 0}, FactionID::CASTLE, blue).townGarrison({})
		.hero({60, 60, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, 400}});
	startWithMap(std::move(scenario));
	revealMap(red);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto & threats = strategy.threats();
	const int3 beside(16, 14, 0);
	EXPECT_NE(threats.endangers(*cb, beside, 1, 2), nullptr);
	EXPECT_EQ(threats.endangers(*cb, beside, 1e9, 2), nullptr) << "an army that would win may go there";
	EXPECT_EQ(threats.endangers(*cb, int3(60, 10, 0), 1, 2), nullptr);
	EXPECT_LT(threats.respite(beside, 1), 2);
	EXPECT_TRUE(threats.invasions().empty());
}

TEST_F(HorizonsThreats, anEnemyThatWentOutOfSightIsReckonedWithForAWhile)
{
	startWithMap(meeting(400));
	revealMap(red);
	const auto * hero = findHeroAt({10, 10, 0});
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto fog = [&]
	{
		setMapVisibility(red, false);
		auto & seen = gameState()->getPlayerTeam(red)->fogOfWarMap;
		for(int x = 2; x < 13; ++x)
			for(int y = 2; y < 20; ++y)
				seen[int3(x, y, 0)] = 1;
	};
	fog();
	ASSERT_FALSE(cb->isVisible(int3(14, 10, 0)));
	gameState()->day += 1;
	strategy.reconsider(*cb);
	EXPECT_NE(strategy.threats().endangers(*cb, hero->visitablePos(), 1), nullptr);
	gameState()->day += horizons::adventureSettings().safety.memoryDays;
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.threats().endangers(*cb, hero->visitablePos(), 1), nullptr) << "by now it may be anywhere";
}

TEST_F(HorizonsThreats, beatingAHeroThatCouldTakeATownIsAGoalOfItsOwn)
{
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(72, false).playerActive(red).playerActive(blue)
		.town({20, 20, 0}, FactionID::CASTLE, red).townGarrison({})
		.hero({14, 26, 0}, HeroTypeID(2), red).heroGarrison({{CreatureID::ARCHER, 300}})
		.hero({28, 20, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, 40}})
		.hero({60, 60, 0}, HeroTypeID(3), blue).heroGarrison({{CreatureID::ARCHER, 60}});
	startWithMap(std::move(scenario));
	revealMap(red);
	const auto cb = makeCallback(red);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto raider = findHeroAt({28, 20, 0})->id;
	const auto * town = findFirst<CGTownInstance>();
	EXPECT_TRUE(strategy.threats().exposes(*town, 1)) << "no hero is hired into it";
	EXPECT_DOUBLE_EQ(strategy.threatWorth(*cb, raider), horizons::adventureSettings().attacks.threatShare * horizons::townWorth(*cb, *town));
	EXPECT_EQ(strategy.threatWorth(*cb, findHeroAt({60, 60, 0})->id), 0);
	const auto * goal = strategy.goalFor(raider);
	ASSERT_NE(goal, nullptr);
	EXPECT_EQ(goal->kind, horizons::Goal::Kind::DEFEAT_HERO);
	EXPECT_EQ(goal->status, horizons::Goal::Status::ACCEPTED);
}

class HorizonsAttack : public HorizonsThreats
{
protected:
	/// An army of 100 archers four tiles from an empty blue town, with a blue army of the given size a day behind it.
	std::optional<horizons::Advance> plan(int relief)
	{
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(72, false).playerActive(red).playerActive(blue)
			.town({24, 10, 0}, FactionID::CASTLE, blue).townGarrison({})
			.hero({14, 10, 0}, HeroTypeID(0), red).heroGarrison({{CreatureID::ARCHER, 100}})
			.hero({30, 10, 0}, HeroTypeID(1), blue).heroGarrison({{CreatureID::ARCHER, static_cast<uint16_t>(relief)}});
		startWithMap(std::move(scenario));
		revealMap(red);
		auto * hero = findHeroByOwner(red);
		hero->setMovementPoints(200);
		const auto cb = makeCallback(red);
		strategy.reconsider(*cb);
		return horizons::planAdventure(*cb, *hero, {}, strategy);
	}
	horizons::Strategy strategy;
};

TEST_F(HorizonsAttack, anEnemyTownWithoutHelpNearIsTaken)
{
	const auto advance = plan(1);
	ASSERT_TRUE(advance);
	const auto * town = findFirst<CGTownInstance>();
	EXPECT_EQ(advance->objective.object, town->id);
	const auto cb = makeCallback(red);
	EXPECT_GT(strategy.conquestWorth(*cb, *town), horizons::townWorth(*cb, *town)) << "its owner has no army to win it back";
}

TEST_F(HorizonsAttack, anEnemyTownAStrongerArmyReachesFirstIsLeftAlone)
{
	const auto advance = plan(400);
	EXPECT_TRUE(!advance || advance->objective.object != findFirst<CGTownInstance>()->id);
	const auto cb = makeCallback(red);
	EXPECT_DOUBLE_EQ(strategy.conquestWorth(*cb, *findFirst<CGTownInstance>()), horizons::townWorth(*cb, *findFirst<CGTownInstance>()));
}

/// The town may have got a defender since it was last seen.
TEST_F(HorizonsAttack, aTownOutOfSightIsLookedAtBeforeItIsEntered)
{
	const auto open = plan(1);
	const auto * town = findFirst<CGTownInstance>();
	const auto * hero = findHeroByOwner(red);
	const int sight = SightWatch::watchRadius(*hero);
	const auto away = [&](const int3 & tile) { return static_cast<int>(tile.dist(town->visitablePos(), int3::DIST_2D)); };
	ASSERT_GT(away(hero->visitablePos()), sight);
	ASSERT_TRUE(open);
	ASSERT_EQ(open->objective.object, town->id);
	EXPECT_LT(away(open->steps.back()), sight) << "a town that needs no second look is walked into";

	gameState()->sightWatch.start(*gameState(), SightWatch::Stage::CONCEAL);
	gameState()->rememberedObjects.start(*gameState());
	const auto cb = makeCallback(red);
	ASSERT_FALSE(cb->isSeenNow(town->visitablePos()));
	horizons::Strategy fresh;
	fresh.reconsider(*cb);
	const auto wary = horizons::planAdventure(*cb, *hero, {}, fresh);
	ASSERT_TRUE(wary);
	ASSERT_EQ(wary->objective.object, town->id);
	EXPECT_EQ(away(wary->steps.back()), sight) << "it stops where it sees the town";
}

/// A hero that walks on loses sight of an enemy, which still stands where it was.
TEST_F(HorizonsThreats, anEnemyAHeroWalkedAwayFromIsNotForgottenTheSameDay)
{
	startWithMap(meeting(400));
	revealMap(red);
	gameState()->sightWatch.start(*gameState(), SightWatch::Stage::CONCEAL);
	gameState()->rememberedObjects.start(*gameState());
	gameState()->heroSightings.start(*gameState());
	const auto * hero = findHeroAt({10, 10, 0});
	const auto * enemy = findHeroByOwner(blue);
	const auto place = enemy->visitablePos();
	const auto beside = hero->visitablePos();
	const auto put = [&](const CGHeroInstance & who, const int3 & tile)
	{
		ChangeObjPos relocate;
		relocate.objid = who.id;
		relocate.nPos = tile;
		relocate.initiator = who.getOwner();
		gameState()->apply(relocate);
	};
	const auto cb = makeCallback(red);
	ASSERT_TRUE(cb->isSeenNow(place));
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	ASSERT_NE(strategy.threats().endangers(*cb, beside, 1), nullptr);

	put(*hero, int3(60, 60, 0));
	ASSERT_FALSE(cb->isSeenNow(place));
	strategy.reconsider(*cb);
	EXPECT_NE(strategy.threats().endangers(*cb, beside, 1), nullptr);

	put(*enemy, int3(5, 65, 0));
	put(*hero, beside);
	ASSERT_TRUE(cb->isSeenNow(place));
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.threats().endangers(*cb, beside, 1), nullptr) << "nobody stands there any more";
}

TEST_F(HorizonsThreats, theSettingSaysWhichGoalsOutOfSightAreLookedAtAgain)
{
	startWithMap(meeting(1).town({40, 10, 0}, FactionID::CASTLE, blue).townGarrison({}).town({40, 40, 0}, FactionID::CASTLE, red).townGarrison({})
		.mine({60, 20, 0}, MapObjectSubID(0), blue).resource({50, 50, 0}, GameResID::GOLD, 10));
	revealMap(red);
	const auto goalAt = [&](Obj kind, PlayerColor owner)
	{
		for(const auto * object : map()->getObjects())
			if(object->ID == kind && object->getOwner() == owner)
				return horizons::Destination{object->id, object->visitablePos()};
		return horizons::Destination{};
	};
	const auto enemyTown = goalAt(Obj::TOWN, blue), ownTown = goalAt(Obj::TOWN, red), mine = goalAt(Obj::MINE, blue), gold = goalAt(Obj::RESOURCE, PlayerColor::UNFLAGGABLE);
	const auto cb = makeCallback(red);
	using horizons::SecondLook;
	using horizons::needsSecondLook;
	for(const auto & goal : {enemyTown, ownTown, mine, gold})
	{
		ASSERT_TRUE(goal.object.hasValue());
		EXPECT_FALSE(needsSecondLook(*cb, goal, SecondLook::ALL)) << "without the fog all known land is in sight";
	}
	gameState()->sightWatch.start(*gameState(), SightWatch::Stage::CONCEAL);
	gameState()->rememberedObjects.start(*gameState());
	EXPECT_TRUE(needsSecondLook(*cb, enemyTown, SecondLook::HOLDS));
	EXPECT_FALSE(needsSecondLook(*cb, ownTown, SecondLook::HOLDS));
	EXPECT_FALSE(needsSecondLook(*cb, mine, SecondLook::HOLDS));
	EXPECT_FALSE(needsSecondLook(*cb, gold, SecondLook::HOLDS));
	EXPECT_TRUE(needsSecondLook(*cb, enemyTown, SecondLook::ALL));
	EXPECT_TRUE(needsSecondLook(*cb, mine, SecondLook::ALL));
	EXPECT_TRUE(needsSecondLook(*cb, gold, SecondLook::ALL));
	EXPECT_FALSE(needsSecondLook(*cb, enemyTown, SecondLook::NONE));
}

/// The search looks at each tile's guards once and prices each step once. Both must say what a fresh look says.
TEST_F(HorizonsThreats, everyRouteNodeAgreesWithAFreshLookAtItsStep)
{
	startWithMap(meeting(5).monster({20, 20, 0}, CreatureID::ARCHER, 12).monster({12, 14, 0}, CreatureID::ARCHER, 12)
		.resource({8, 12, 0}, GameResID::GOLD, 10));
	for(int y = 0; y < 30; ++y)
		map()->getTile(int3(26, y, 0)).terrainType = TerrainId::ROCK;
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(150);
	const auto cb = makeCallback(red);
	CPathsInfo paths(cb->getMapSize(), hero);
	auto config = std::make_shared<SingleHeroPathfinderConfig>(paths, *cb, hero);
	config->options.turnLimit = 3;
	cb->calculatePaths(config);
	CPathfinderHelper fresh(*cb, hero, config->options);
	int steps = 0, guarded = 0;
	for(int x = 0; x < 72; ++x)
		for(int y = 0; y < 72; ++y)
		{
			const auto * node = paths.getNode(int3(x, y, 0), EPathfindingLayer::LAND);
			if(!node->reachable() || !node->theNodeBefore)
				continue;
			const auto & before = *node->theNodeBefore;
			fresh.updateTurnInfo(node->turns);
			const int available = node->turns == before.turns ? before.moveRemains : fresh.getMaxMovePoints(EPathfindingLayer::LAND);
			const int cost = fresh.getMovementCost(before.coord, node->coord, EPathfindingLayer::LAND, available, true, nullptr, nullptr, before.layer);
			EXPECT_EQ(node->moveRemains, available - cost) << node->coord.toString();
			const bool held = !cb->getGuardingCreatures(node->coord, hero).empty();
			EXPECT_EQ(fresh.isTileGuarded(node->coord), held);
			EXPECT_EQ(node->action == EPathNodeAction::BATTLE, held || node->coord == findHeroByOwner(blue)->visitablePos()) << node->coord.toString();
			++steps;
			guarded += held;
		}
	EXPECT_GT(steps, 1000);
	EXPECT_GT(guarded, 5);
}

/// A search may stop anywhere: what is nearer than its frontier is final, and it ends as an unbroken one does.
/// The book relies on it for readers that want one place only.
TEST_F(HorizonsThreats, aRouteSearchThatStopsAndGoesOnAgreesWithAnUnbrokenOne)
{
	startWithMap(meeting(5).monster({20, 20, 0}, CreatureID::ARCHER, 12).town({30, 12, 0}, FactionID::CASTLE, red)
		.resource({8, 12, 0}, GameResID::GOLD, 10));
	for(int y = 0; y < 60; ++y)
	{
		map()->getTile(int3(26, y, 0)).terrainType = TerrainId::ROCK;
		map()->getTile(int3(45, y, 0)).terrainType = TerrainId::WATER;
	}
	revealMap(red);
	auto * hero = findHeroAt({10, 10, 0});
	hero->setMovementPoints(150);
	const auto cb = makeCallback(red);
	const auto configured = [&](CPathsInfo & paths)
	{
		auto config = std::make_shared<SingleHeroPathfinderConfig>(paths, *cb, hero);
		config->options.turnLimit = 5;
		return config;
	};
	CPathsInfo whole(cb->getMapSize(), hero);
	cb->calculatePaths(configured(whole));
	const auto same = [&](const CPathsInfo & paths, float settled)
	{
		int final = 0;
		for(int x = 0; x < 72; ++x)
			for(int y = 0; y < 72; ++y)
				for(EPathfindingLayer layer = EPathfindingLayer::LAND; layer < EPathfindingLayer::NUM_LAYERS; layer.advance(1))
				{
					const auto * expected = whole.getNode(int3(x, y, 0), layer);
					const auto * actual = paths.getNode(int3(x, y, 0), layer);
					if(std::min(expected->getCost(), actual->getCost()) >= settled)
						continue;
					++final;
					EXPECT_EQ(actual->getCost(), expected->getCost()) << x << ' ' << y;
					EXPECT_EQ(actual->moveRemains, expected->moveRemains) << x << ' ' << y;
					EXPECT_EQ(actual->turns, expected->turns) << x << ' ' << y;
					EXPECT_EQ(actual->action, expected->action) << x << ' ' << y;
					EXPECT_EQ(actual->theNodeBefore ? actual->theNodeBefore->coord : int3(-1), expected->theNodeBefore ? expected->theNodeBefore->coord : int3(-1)) << x << ' ' << y;
				}
		return final;
	};
	CPathsInfo paths(cb->getMapSize(), hero);
	CPathfinder search(*gameState(), configured(paths));
	search.begin();
	int stops = 0, before = 0;
	for(int steps = 0; search.step(); ++steps)
		if(steps % 400 == 0)
		{
			const int final = same(paths, search.frontier());
			EXPECT_GE(final, before);
			before = final;
			++stops;
		}
	EXPECT_GT(stops, 5);
	EXPECT_EQ(search.frontier(), std::numeric_limits<float>::max());
	EXPECT_GT(same(paths, search.frontier()), 2000);

	const std::vector<int3> places{{11, 10, 0}, {30, 12, 0}, {14, 10, 0}, {20, 20, 0}, {45, 5, 0}, {26, 5, 0}, {70, 70, 0}, {8, 12, 0}};
	for(const double limit : {0.5, 2.0, horizons::RouteBook::unreachable})
	{
		horizons::RouteBook book;
		for(const auto & place : places)
		{
			const auto * node = whole.getPathInfo(place);
			const double expected = node->reachable() ? node->getCost() : horizons::RouteBook::unreachable;
			const double days = book.days(*cb, *hero, place, limit);
			EXPECT_EQ(days < limit, expected < limit) << place.toString() << ' ' << limit;
			if(expected < limit)
				EXPECT_EQ(days, expected) << place.toString() << ' ' << limit;
		}
	}
	horizons::RouteBook book;
	for(const auto & place : places)
	{
		CGPath expected, actual;
		ASSERT_EQ(book.toward(*cb, *hero, place).getPath(actual, place), whole.getPath(expected, place)) << place.toString();
		ASSERT_EQ(actual.nodes.size(), expected.nodes.size()) << place.toString();
		for(size_t i = 0; i < actual.nodes.size(); ++i)
			EXPECT_EQ(actual.nodes[i].coord, expected.nodes[i].coord);
		book.recheck(*cb); // Cuts the search short; the next reader starts it again if it has to.
	}
	same(book.of(*cb, *hero), std::numeric_limits<float>::max());
}

TEST(HorizonsRewards, onlyACloseFightIsPricedWithTheWholeArmy)
{
	horizons::FightSettings fights;
	EXPECT_EQ(fights.ruinChance(1.0), 0) << "without the setting";
	fights.ruinFrom = 0.7;
	fights.ruinAtParity = 0.3;
	EXPECT_EQ(fights.ruinChance(0.5), 0);
	EXPECT_EQ(fights.ruinChance(0.7), 0);
	EXPECT_NEAR(fights.ruinChance(0.85), 0.15, 1e-9);
	EXPECT_NEAR(fights.ruinChance(1.0), 0.3, 1e-9);
	EXPECT_LE(fights.ruinChance(10), 1.0);
}
