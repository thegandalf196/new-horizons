/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "ArmyRefit.h"
#include "GuardForecast.h"
#include "RewardRows.h"
#include "Strategy.h"
#include "Voyages.h"
#include "../../test/mock/GameHandlerTestServer.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/IObjectInterface.h"
#include "../../lib/mapping/TerrainTile.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../server/CGameHandler.h"

namespace
{
using horizons::Goal;
using horizons::Strategy;
const PlayerColor player(0);
const int3 door(18, 10, 0);

class HorizonsStrategy : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }

	TinyH3M::TinyH3MBuilder field(int archers)
	{
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(36, false).playerActive(player).playerActive(PlayerColor(1))
			.hero({10, 10, 0}, HeroTypeID(0), player).heroGarrison({{CreatureID::ARCHER, static_cast<uint16_t>(archers)}});
		return scenario;
	}

	/// Starts the scenario with a rock wall between the hero's side and the rest, open only at the door.
	std::shared_ptr<CCallback> startWalled(TinyH3M::TinyH3MBuilder scenario)
	{
		startWithMap(std::move(scenario));
		for(int y = 0; y < 36; ++y)
			if(y != door.y)
				map()->getTile(int3(door.x, y, 0)).terrainType = TerrainId::ROCK;
		revealMap(player);
		return makeCallback(player);
	}

	void setArchers(CGHeroInstance & hero, int count)
	{
		hero.setStackCount(SlotID(0), count);
	}

	Goal goalAtDoor(CCallback & cb)
	{
		Strategy strategy;
		strategy.reconsider(cb);
		const auto * goal = strategy.goalFor(findObjectAt(door)->id);
		EXPECT_NE(goal, nullptr);
		return goal ? *goal : Goal{};
	}
};
}

TEST_F(HorizonsStrategy, aGuardIsWorthWhatLiesBehindIt)
{
	const auto cb = startWalled(field(400)
		.monster(door, CreatureID::ARCHER, 30)
		.monster({5, 25, 0}, CreatureID::ARCHER, 30)
		.mine({28, 10, 0}, 6, PlayerColor::NEUTRAL)
		.artifact({30, 20, 0}, ArtifactID(7)));
	Strategy strategy;
	strategy.reconsider(*cb);
	const auto * exit = strategy.goalFor(findObjectAt(door)->id);
	const auto * bystander = strategy.goalFor(findObjectAt({5, 25, 0})->id);
	ASSERT_TRUE(exit && bystander);
	const auto & settings = horizons::adventureSettings();
	EXPECT_NEAR(exit->value, settings.goals.beyondShare * (settings.value(Obj::MINE) + settings.value(Obj::ARTIFACT)), 0.01);
	EXPECT_EQ(bystander->value, 0) << "a guard in the open field opens nothing";
	const auto advance = horizons::planAdventure(*cb, *findHeroByOwner(player), {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object, exit->target);
}

/// A rival's town is seen over a strip of unexplored land. Where the map seals that strip, exploring leads nowhere.
TEST_F(HorizonsStrategy, aTownBehindASealedBorderDoesNotDrawTheHero)
{
	startWithMap(field(50).town({28, 10, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({}));
	std::vector<int3> barriers;
	for(int y = 0; y < 36; ++y)
		for(const int x : {18, 19})
		{
			map()->getTile(int3(x, y, 0)).terrainType = TerrainId::ROCK;
			barriers.emplace_back(x, y, 0);
		}
	revealMap(player);
	auto * team = gameState()->getPlayerTeam(player);
	for(int y = 0; y < 36; ++y)
		for(int x = 16; x < 22; ++x)
			team->fogOfWarMap[int3(x, y, 0)] = 0;
	const auto cb = makeCallback(player);
	struct View
	{
		double lead = 0;
		bool goal = false;
	};
	const auto look = [&]
	{
		Strategy strategy;
		strategy.reconsider(*cb);
		View view;
		for(int y = 0; y < 36; ++y)
			view.lead = std::max(view.lead, strategy.leadWorth({15, y, 0}, 5));
		view.goal = strategy.knowsTown();
		return view;
	};
	const auto open = look();
	EXPECT_GT(open.lead, 0) << "without barriers the way may still be found";
	EXPECT_TRUE(open.goal);
	map()->setProtectedAdventureMobilityTiles(barriers);
	const auto sealed = look();
	EXPECT_EQ(sealed.lead, 0);
	EXPECT_FALSE(sealed.goal) << "a town nobody can take is no reason to explore less";
	map()->getTile(int3(18, 5, 0)).terrainType = TerrainId::GRASS;
	map()->getTile(int3(19, 5, 0)).terrainType = TerrainId::GRASS;
	const auto gap = look();
	EXPECT_GT(gap.lead, 0) << "a barrier stops flight, not a walk through a gap";
	EXPECT_TRUE(gap.goal);
}

TEST_F(HorizonsStrategy, aRefusedGoalIsAcceptedOnceTheArmyHasThePower)
{
	const auto cb = startWalled(field(20).monster(door, CreatureID::ARCHER, 60).mine({28, 10, 0}, 6, PlayerColor::NEUTRAL));
	auto * hero = findHeroByOwner(player);
	Strategy strategy;
	strategy.reconsider(*cb);
	const auto target = findObjectAt(door)->id;
	ASSERT_NE(strategy.goalFor(target), nullptr);
	const auto refused = *strategy.goalFor(target);
	EXPECT_EQ(refused.status, Goal::Status::SHORT_OF_POWER);
	EXPECT_LT(refused.held, refused.required);
	EXPECT_TRUE(strategy.shortOfPower());
	ASSERT_NE(strategy.obstacle(), nullptr);
	EXPECT_EQ(strategy.obstacle()->target, target) << "the reason an idle hero gives";
	setArchers(*hero, 400);
	strategy.reconsider(*cb);
	const auto accepted = *strategy.goalFor(target);
	EXPECT_EQ(accepted.status, Goal::Status::ACCEPTED);
	EXPECT_EQ(accepted.required, refused.required) << "the guard did not change";
	EXPECT_EQ(strategy.obstacle(), nullptr);
}

TEST_F(HorizonsStrategy, aGoalRefusedForLongNoLongerWaitsForTheLargestGuard)
{
	const auto cb = startWalled(field(100).monster(door, CreatureID::ARCHER, 30).mine({28, 10, 0}, 6, PlayerColor::NEUTRAL));
	auto * hero = findHeroByOwner(player);
	const double cautious = goalAtDoor(*cb).required;
	const auto shrinkTo = [&](double share)
	{
		for(int count = 100; count > 1 && horizons::fieldPower(*hero) > share * cautious; --count)
			setArchers(*hero, count);
	};
	shrinkTo(0.96);
	Strategy strategy;
	const auto target = findObjectAt(door)->id;
	const int patience = horizons::adventureSettings().goals.patienceDays;
	const auto statusOn = [&](int day)
	{
		gameState()->day = day;
		strategy.reconsider(*cb);
		return strategy.goalFor(target)->status;
	};
	EXPECT_EQ(statusOn(1), Goal::Status::SHORT_OF_POWER);
	EXPECT_EQ(statusOn(patience), Goal::Status::SHORT_OF_POWER) << "one day early";
	EXPECT_EQ(statusOn(patience + 1), Goal::Status::ACCEPTED);
	EXPECT_LT(strategy.goalFor(target)->required, cautious);
	EXPECT_EQ(statusOn(patience + 1), Goal::Status::ACCEPTED) << "the next look keeps the decision";
	shrinkTo(0.6);
	EXPECT_EQ(statusOn(patience + 2), Goal::Status::SHORT_OF_POWER) << "a hopeless fight stays refused";
}

TEST_F(HorizonsStrategy, aLargePrizeDoesNotMakeACloseFightAcceptable)
{
	const auto cb = startWalled(field(100).monster(door, CreatureID::ARCHER, 60)
		.town({28, 10, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL).townGarrison({}));
	auto * hero = findHeroByOwner(player);
	Strategy strategy;
	// Between the planner's limit and the power the goal requires.
	const double each = horizons::fieldPower(*hero) / 100;
	strategy.reconsider(*cb);
	const double required = strategy.goalFor(findObjectAt(door)->id)->required;
	setArchers(*hero, static_cast<int>(0.9 * required / each));
	strategy.reconsider(*cb);
	EXPECT_GT(strategy.goalFor(findObjectAt(door)->id)->value, 10000);
	const auto advance = horizons::planAdventure(*cb, *hero, {}, strategy);
	EXPECT_TRUE(!advance || advance->objective.object != findObjectAt(door)->id);
}

TEST_F(HorizonsStrategy, armiesThatAreTooWeakAloneAreGatheredAndThenTheGoalIsAccepted)
{
	const auto cb = startWalled(field(50).hero({8, 12, 0}, HeroTypeID(1), player).heroGarrison({{CreatureID::ARCHER, 50}})
		.monster(door, CreatureID::ARCHER, 30).mine({28, 10, 0}, 6, PlayerColor::NEUTRAL));
	auto * first = findHeroAt({10, 10, 0});
	auto * second = findHeroAt({8, 12, 0});
	ASSERT_TRUE(first && second);
	const auto required = goalAtDoor(*cb).required;
	const double each = std::max(horizons::fieldPower(*first), horizons::fieldPower(*second)) / 50;
	const int half = static_cast<int>(0.7 * required / each);
	setArchers(*first, half);
	setArchers(*second, half);
	Strategy strategy;
	strategy.reconsider(*cb);
	const auto target = findObjectAt(door)->id;
	EXPECT_EQ(strategy.goalFor(target)->status, Goal::Status::SHORT_OF_POWER);
	ASSERT_TRUE(strategy.gathering());
	EXPECT_EQ(strategy.gathering()->goal.target, target);
	auto * carrier = strategy.gathering()->goal.carrier == first->id ? first : second;
	auto * donor = carrier == first ? second : first;
	setArchers(*carrier, 2 * half - 1);
	setArchers(*donor, 1);
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.goalFor(target)->status, Goal::Status::ACCEPTED);
	EXPECT_FALSE(strategy.gathering());
}

TEST_F(HorizonsStrategy, aLoadedGameArrivesAtTheSameGoals)
{
	const auto cb = startWalled(field(20).monster(door, CreatureID::ARCHER, 60)
		.monster({5, 25, 0}, CreatureID::ARCHER, 8)
		.town({28, 10, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL).townGarrison({}));
	Strategy played;
	played.reconsider(*cb); // It has a memory of refusals by now.
	setArchers(*findHeroByOwner(player), 35);
	played.reconsider(*cb);
	Strategy loaded;
	loaded.reconsider(*cb);
	ASSERT_FALSE(loaded.goals().empty());
	EXPECT_EQ(played.goals(), loaded.goals());
	const auto town = std::ranges::find(loaded.goals(), Goal::Kind::TAKE_TOWN, &Goal::kind);
	ASSERT_NE(town, loaded.goals().end());
	EXPECT_EQ(town->status, Goal::Status::BEHIND_BLOCKER);
	EXPECT_EQ(town->awaited, findObjectAt(door)->id.getNum());
}

TEST_F(HorizonsStrategy, aLockSendsAHeroToItsTentAndThenThroughTheGate)
{
	const auto cb = startWalled(field(5).borderGuard(door, 2).keymaster({12, 20, 0}, 2)
		.town({28, 10, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL).townGarrison({}));
	auto * hero = findHeroByOwner(player);
	hero->setMovementPoints(2000);
	const auto * tent = findObjectAt({12, 20, 0});
	const auto target = findObjectAt(door)->id;
	Strategy strategy;
	strategy.reconsider(*cb);
	ASSERT_NE(strategy.goalFor(target), nullptr);
	EXPECT_EQ(strategy.goalFor(target)->status, Goal::Status::NEEDS_KEY);
	EXPECT_EQ(strategy.goalFor(target)->awaited, 2);
	EXPECT_DOUBLE_EQ(strategy.keyWorth(*tent), strategy.goalFor(target)->value) << "the tent is worth what its lock keeps shut";
	const auto toTent = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(toTent);
	EXPECT_EQ(toTent->objective.object, tent->id);

	ChangeObjectVisitors visit;
	visit.mode = ChangeObjectVisitors::VISITOR_ADD_PLAYER;
	visit.hero = hero->id;
	visit.object = tent->id;
	apply(visit);
	strategy.reconsider(*cb);
	EXPECT_EQ(strategy.goalFor(target)->status, Goal::Status::ACCEPTED);
	const auto toGate = horizons::planAdventure(*cb, *hero, {}, strategy);
	ASSERT_TRUE(toGate);
	EXPECT_EQ(toGate->objective.object, target);
}

TEST_F(HorizonsStrategy, aPaidLessonIsTakenOnlyWithGoldBeyondTheHallSavings)
{
	const auto cb = startWalled(field(20));
	const auto * price = horizons::adventureSettings().priceOf(Obj::SCHOOL_OF_WAR);
	ASSERT_NE(price, nullptr);
	EXPECT_EQ(horizons::adventureSettings().priceOf(Obj::ARENA), nullptr) << "a free visit has no price";
	const int gold = cb->getResourceAmount(GameResID::GOLD);
	const int fee = (*price)[GameResID::GOLD];
	ASSERT_GE(gold, fee);
	Strategy strategy;
	EXPECT_TRUE(strategy.affords(*cb, *price));
	strategy.saveForHall(gold - fee);
	EXPECT_TRUE(strategy.affords(*cb, *price));
	strategy.saveForHall(gold - fee + 1);
	EXPECT_FALSE(strategy.affords(*cb, *price));
}

TEST_F(HorizonsStrategy, experienceCountsInFullOnlyForTheLeader)
{
	const auto cb = startWalled(field(50).hero({8, 12, 0}, HeroTypeID(1), player).heroGarrison({{CreatureID::ARCHER, 5}}));
	Strategy strategy;
	strategy.reconsider(*cb);
	const auto * first = findHeroAt({10, 10, 0});
	const auto * second = findHeroAt({8, 12, 0});
	ASSERT_TRUE(first && second);
	EXPECT_EQ(strategy.leader(), first->id) << "of two equal commanders the one with the stronger army leads";
	const auto & settings = horizons::adventureSettings();
	EXPECT_DOUBLE_EQ(strategy.experienceWorth(*first), settings.experiencePoint);
	EXPECT_DOUBLE_EQ(strategy.experienceWorth(*second), settings.experiencePoint * settings.escortExperience);
}

namespace
{
class HorizonsCappedRefit : public TinyMapGameTest
{
	Services * gameServices() override { return LIBRARY; }
	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.leadershipMode = LeadershipMode::HARD;
	}
};
}

TEST_F(HorizonsCappedRefit, sevenWeakStacksMakeRoomForTheBestTroopsTheHeroMayLead)
{
	namespace hard = newHorizonsHeroes::hardLeadership;
	const auto creature = [](const char * key) { return CreatureID(CreatureID::decode(key)); };
	const auto angel = creature("core:angel");
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36, false).playerActive(player)
		.town({15, 15, 0}, FactionID::CASTLE, player).townGarrison({{angel, 30}})
		.hero({15, 15, 0}, HeroTypeID(0), player).heroGarrison({{CreatureID::ARCHER, 3}, {creature("core:pikeman"), 2},
			{creature("core:halberdier"), 3}, {creature("core:marksman"), 3}, {creature("core:goblin"), 3},
			{creature("core:gnoll"), 3}, {creature("core:skeleton"), 3}});
	startWithMap(std::move(scenario));
	revealMap(player);
	auto * hero = findHeroByOwner(player);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_TRUE(hero && town);
	if(!town->getVisitingHero()) town->setVisitingHero(hero);
	ASSERT_TRUE(hard::active(*hero));
	ASSERT_EQ(hero->stacksCount(), 7);
	const auto cb = makeCallback(player);
	const auto plan = horizons::planRefits(*cb, *town, *hero, 0);
	ASSERT_FALSE(plan.empty());
	const auto & first = plan.front();
	EXPECT_EQ(first.creature, angel);
	EXPECT_TRUE(first.replaces);
	EXPECT_EQ(first.slot, SlotID(1)) << "the two pikemen are the weakest stack";
	EXPECT_LE(first.count, hard::maximum(*hero, angel, hard::slotsOf(*hero)));
	EXPECT_GT(first.gain, 0);
	int angels = 0;
	for(const auto & refit : plan)
		angels += refit.creature == angel ? refit.count : 0;
	EXPECT_LE(angels, 30) << "no more than the garrison has";
}

TEST_F(HorizonsCappedRefit, aGarrisonTheHeroMayNotLeadIsNotSwapped)
{
	const auto angel = CreatureID(CreatureID::decode("core:angel"));
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36, false).playerActive(player)
		.town({15, 15, 0}, FactionID::CASTLE, player).townGarrison({{angel, 500}})
		.hero({15, 15, 0}, HeroTypeID(0), player).heroGarrison({{CreatureID::ARCHER, 3}});
	startWithMap(std::move(scenario));
	revealMap(player);
	auto * hero = findHeroByOwner(player);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_TRUE(hero && town);
	if(!town->getVisitingHero()) town->setVisitingHero(hero);
	ASSERT_TRUE(newHorizonsHeroes::hardLeadership::active(*hero));
	const auto cb = makeCallback(player);
	EXPECT_TRUE(hero->canBeMergedWith(*town)) << "there are slots enough";
	EXPECT_FALSE(horizons::canSwapGarrisonHero(*cb, *town)) << "but the server moves every creature or none";
	town->eraseStack(town->Slots().begin()->first);
	EXPECT_TRUE(horizons::canSwapGarrisonHero(*cb, *town));
}

TEST_F(HorizonsCappedRefit, theVisitorsTroopsAreUpgradedWhereItsTownTrainsBetterOnes)
{
	const auto pikeman = CreatureID(CreatureID::decode("core:pikeman"));
	const auto halberdier = CreatureID(CreatureID::decode("core:halberdier"));
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36, false).playerActive(player)
		.town({15, 15, 0}, FactionID::CASTLE, player).townGarrison({})
		.hero({15, 15, 0}, HeroTypeID(0), player).heroGarrison({{pikeman, 10}});
	startWithMap(std::move(scenario));
	revealMap(player);
	auto * hero = findHeroByOwner(player);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_TRUE(hero && town);
	if(!town->getVisitingHero()) town->setVisitingHero(hero);
	grantResources(player, GameResID::GOLD, 10000);
	const auto cb = makeCallback(player);
	town->addBuilding(BuildingID::DWELL_LVL_1);
	EXPECT_FALSE(horizons::planUpgrade(*cb, *town, 0)) << "the barracks train nothing better";
	town->addBuilding(BuildingID::DWELL_LVL_1_UP);
	town->creatures.at(0).second.push_back(halberdier);
	const auto upgrade = horizons::planUpgrade(*cb, *town, 0);
	ASSERT_TRUE(upgrade);
	EXPECT_EQ(upgrade->creature, halberdier);
	EXPECT_FALSE(horizons::planUpgrade(*cb, *town, cb->getResourceAmount(GameResID::GOLD))) << "all of the gold is spoken for";
}

/// A strait cuts the map in two; the town on the far side is in sight.
class HorizonsVoyage : public HorizonsStrategy
{
protected:
	std::shared_ptr<CCallback> startAtTheCoast(bool scoutAcross = false)
	{
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(36, false).playerActive(player).playerActive(PlayerColor(1))
			.town({12, 10, 0}, FactionID::CASTLE, player).townGarrison({})
			.hero({12, 10, 0}, HeroTypeID(0), player).heroGarrison({{CreatureID::ARCHER, 50}})
			.town({30, 20, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({});
		if(scoutAcross)
			scenario.hero({28, 25, 0}, HeroTypeID(1), player).heroGarrison({{CreatureID::ARCHER, 1}});
		startWithMap(std::move(scenario));
		for(int y = 0; y < 36; ++y)
			for(int x = 14; x < 20; ++x)
				map()->getTile(int3(x, y, 0)).terrainType = ETerrainId::WATER;
		for(int x = 9; x < 14; ++x)
			map()->getTile(int3(x, 12, 0)).terrainType = ETerrainId::WATER;
		revealMap(player);
		return makeCallback(player);
	}
};

TEST_F(HorizonsVoyage, aTownAcrossTheWaterNeedsABoatFromTheYardThatReachesIt)
{
	const auto cb = startAtTheCoast();
	const auto & towns = cb->getTownsInfo();
	ASSERT_EQ(towns.size(), 1u);
	auto * town = gameState()->getTown(towns.front()->id);
	ObjectInstanceID overseas;
	for(const auto * object : cb->getAllVisitableObjs())
		if(object->ID == Obj::TOWN && object->getOwner() == PlayerColor(1))
			overseas = object->id;
	town->addBuilding(BuildingID::SHIPYARD);
	ASSERT_EQ(town->shipyardStatus(), IBoatGenerator::GOOD);
	Strategy strategy;
	strategy.reconsider(*cb);
	ASSERT_EQ(strategy.voyages().size(), 1u);
	EXPECT_EQ(strategy.voyages().front().yard, town->id);
	const auto * goal = strategy.goalFor(overseas);
	ASSERT_NE(goal, nullptr);
	EXPECT_EQ(goal->status, Goal::Status::NEEDS_BOAT);
	EXPECT_EQ(goal->awaited, town->id.getNum());
	const auto & hero = *cb->getHeroesInfo().front();
	EXPECT_GT(strategy.boatWorth(*cb, hero, town->id), 0);
	grantResources(player, GameResID::WOOD, -cb->getResourceAmount(GameResID::WOOD));
	EXPECT_EQ(strategy.boatWorth(*cb, hero, town->id), 0) << "no wood to build it with";
}

TEST_F(HorizonsVoyage, aScoutAshoreLeavesTheLandWorthAVoyageForTheArmy)
{
	const auto cb = startAtTheCoast(true);
	auto * town = gameState()->getTown(cb->getTownsInfo().front()->id);
	town->addBuilding(BuildingID::SHIPYARD);
	Strategy strategy;
	strategy.reconsider(*cb);
	ASSERT_FALSE(strategy.voyages().empty());
	const auto & voyage = strategy.voyages().front();
	EXPECT_FALSE(voyage.coasts.empty()) << "the scout is there, the army is not";
	EXPECT_GT(voyage.worth, voyage.scouting) << "another scout has nothing to add";
	const auto heroes = cb->getHeroesInfo();
	ASSERT_EQ(heroes.size(), 2u);
	const auto [scout, army] = std::ranges::minmax(heroes, {}, [](const CGHeroInstance * hero) { return hero->getArmyStrength(); });
	EXPECT_GT(strategy.boatWorth(*cb, *army, town->id), strategy.boatWorth(*cb, *scout, town->id));
	EXPECT_EQ(strategy.landingCost(*army, town->visitablePos()), 0) << "it is not at sea";
}

TEST_F(HorizonsVoyage, onlyABoatAtItsOwnShoreSavesTheYardAnother)
{
	const auto cb = startAtTheCoast(true);
	auto * town = gameState()->getTown(cb->getTownsInfo().front()->id);
	town->addBuilding(BuildingID::SHIPYARD);
	GameHandlerTestServer server(gameState(), player);
	CGameHandler handler(server, gameState());
	const auto heroes = cb->getHeroesInfo();
	ASSERT_EQ(heroes.size(), 2u);
	const auto [scout, army] = std::ranges::minmax(heroes, {}, [](const CGHeroInstance * hero) { return hero->getArmyStrength(); });

	handler.createBoat({19, 9, 0}, BoatId::CASTLE, player);
	Strategy strategy;
	strategy.reconsider(*cb);
	ASSERT_FALSE(strategy.voyages().empty());
	EXPECT_EQ(strategy.voyages().front().boat, ObjectInstanceID::NONE) << "nobody at the yard gets to the far shore";
	EXPECT_GT(strategy.boatWorth(*cb, *army, town->id), 0);

	handler.createBoat({14, 9, 0}, BoatId::CASTLE, player);
	strategy.reconsider(*cb);
	ASSERT_FALSE(strategy.voyages().empty());
	const auto waiting = strategy.voyages().front().boat;
	ASSERT_NE(waiting, ObjectInstanceID::NONE);
	EXPECT_EQ(strategy.boatWorth(*cb, *army, town->id), 0) << "one waits already";
	EXPECT_GT(strategy.boardingWorth(*army, waiting), 0);
	EXPECT_EQ(strategy.boardingWorth(*scout, waiting), 0) << "the army is near enough to sail itself";
}

TEST_F(HorizonsStrategy, aGuardBeforeTheOnlyShipyardIsWorthTheVoyage)
{
	auto scenario = field(400);
	scenario.monster(door, CreatureID::ARCHER, 30).town({33, 20, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({});
	const auto cb = startWalled(std::move(scenario));
	for(int y = 0; y < 36; ++y)
		for(int x = 22; x < 28; ++x)
			map()->getTile(int3(x, y, 0)).terrainType = ETerrainId::WATER;
	Strategy strategy;
	strategy.reconsider(*cb);
	const auto * guard = strategy.goalFor(findObjectAt(door)->id);
	ASSERT_NE(guard, nullptr);
	const double withoutYard = guard->value;

	GameHandlerTestServer server(gameState(), player);
	CGameHandler handler(server, gameState());
	NewObject placed;
	placed.newObject = handler.createNewObject({21, 10, 0}, Obj::SHIPYARD, MapObjectSubID(0));
	placed.initiator = player;
	gameState()->apply(placed);
	strategy.reconsider(*cb);
	guard = strategy.goalFor(findObjectAt(door)->id);
	ASSERT_NE(guard, nullptr);
	EXPECT_GT(guard->value, 2 * withoutYard) << "a town lies across the water";
	EXPECT_TRUE(strategy.voyages().empty()) << "nobody gets to the yard yet";
}
