/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "DwellingGoal.h"
#include "Reinforcements.h"
#include "GuardForecast.h"
#include "Marketplace.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "../../test/OriginalDataRequirement.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/pathfinder/NewHorizonsMarchLeft.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/StartInfo.h"

class HorizonsAdventurePlanner : public TinyMapGameTest
{
	Services * gameServices() override { return LIBRARY; }
};

TEST_F(HorizonsAdventurePlanner, guardedChoicesUseVisibleTroopsAndAReachableFirstStep)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36,false).playerActive(player).playerActive(PlayerColor(1))
		.hero({14,10,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,80}})
		.monster({10,10,0},CreatureID(CreatureID::decode("core:walkingDead")),8)
		.monster({17,10,0},CreatureID::ARCHER,800);
	startWithMap(std::move(map));
	revealMap(player);
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(hero,nullptr);
	hero->setMovementPoints(2000);
	auto cb = makeCallback(player);
	const auto advance = horizons::planAdventure(*cb,*hero,{});
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object,findObjectAt({10,10,0})->id);
	ASSERT_FALSE(advance->steps.empty());
	EXPECT_TRUE(hero->visitablePos().areNeighbours(advance->steps.front()));
	EXPECT_GT(advance->loss,0u);
}

TEST_F(HorizonsAdventurePlanner, anIdleHeroClearsTheCheapestBeatableGuardInsteadOfResting)
{
	// All for One seed 631: with every reward and frontier used up, a guard's
	// flat reward stayed below its projected loss and the heroes rested for good.
	// Calibrate the counts so the guard is safe (ratio < 0.5) yet 0.8 * loss > 400.
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36,false).playerActive(player).playerActive(PlayerColor(1))
		.hero({14,10,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,400}})
		.monster({10,10,0},CreatureID(CreatureID::decode("core:walkingDead")),60)
		.monster({20,10,0},CreatureID::ARCHER,320);
	startWithMap(std::move(map));
	revealMap(player); // Nothing left to scout.
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(hero,nullptr);
	hero->setMovementPoints(2000);
	auto cb = makeCallback(player);
	const auto advance = horizons::planAdventure(*cb,*hero,{});
	ASSERT_TRUE(advance) << "Resting here would repeat every day";
	EXPECT_EQ(advance->objective.object,findObjectAt({10,10,0})->id) << "The weak guard, not the near-equal archers";
	EXPECT_GT(0.8 * static_cast<double>(advance->loss),400.0) << "The scenario must reproduce a non-positive score";
	ASSERT_FALSE(advance->steps.empty());
	EXPECT_TRUE(hero->visitablePos().areNeighbours(advance->steps.front()));
}

TEST_F(HorizonsAdventurePlanner, aKeymastersTentIsAGoalOnlyUntilThePlayerHasVisitedIt)
{
	// A tent remembers the player, not the hero. Asked about the hero it always answered
	// "not visited", so every hero of a computer player walked back to it day after day.
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36,false).playerActive(player).playerActive(PlayerColor(1))
		.hero({10,10,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,5}})
		.keymaster({15,10,0},0);
	startWithMap(std::move(map));
	revealMap(player); // Nothing to scout: the tent is the only goal.
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(hero,nullptr);
	hero->setMovementPoints(2000);
	const auto * tent = findObjectAt({15,10,0});
	ASSERT_NE(tent,nullptr);
	auto cb = makeCallback(player);
	const auto first = horizons::planAdventure(*cb,*hero,{});
	ASSERT_TRUE(first);
	EXPECT_EQ(first->objective.object,tent->id);

	ChangeObjectVisitors visit;
	visit.mode = ChangeObjectVisitors::VISITOR_ADD_PLAYER;
	visit.hero = hero->id;
	visit.object = tent->id;
	apply(visit);
	ASSERT_TRUE(tent->wasVisited(player));
	const auto again = horizons::planAdventure(*cb,*hero,{});
	EXPECT_TRUE(!again || again->objective.object != tent->id) << "The visited tent must not draw the hero back";
}

TEST_F(HorizonsAdventurePlanner, aSiegeWorkshopIsATrainerThatEachHeroVisitsOnce)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36,false).playerActive(player).playerActive(PlayerColor(1))
		.hero({10,10,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,5}})
		.hero({30,30,0},HeroTypeID(1),player).heroGarrison({{CreatureID::ARCHER,5}})
		.plainObject({15,10,0},Obj::WAR_MACHINE_FACTORY);
	startWithMap(std::move(map));
	revealMap(player);
	auto * hero = findHeroAt({10,10,0});
	const auto * other = findHeroAt({30,30,0});
	ASSERT_TRUE(hero && other);
	hero->setMovementPoints(2000);
	const auto * workshop = findObjectAt({15,10,0});
	ASSERT_NE(workshop,nullptr);
	const auto & settings = horizons::adventureSettings();
	EXPECT_EQ(settings.rewardFor(*workshop,player,hero),settings.value(Obj::MERCENARY_CAMP));
	auto cb = makeCallback(player);
	const auto first = horizons::planAdventure(*cb,*hero,{});
	ASSERT_TRUE(first);
	EXPECT_EQ(first->objective.object,workshop->id);

	ChangeObjectVisitors visit;
	visit.mode = ChangeObjectVisitors::VISITOR_ADD_HERO;
	visit.hero = hero->id;
	visit.object = workshop->id;
	apply(visit);
	EXPECT_EQ(settings.rewardFor(*workshop,player,hero),0);
	EXPECT_GT(settings.rewardFor(*workshop,player,other),0) << "another hero of the player may still train there";
	const auto again = horizons::planAdventure(*cb,*hero,{});
	EXPECT_TRUE(!again || again->objective.object != workshop->id);
}

TEST_F(HorizonsAdventurePlanner, consumedDirectedEdgeCannotSpendMovementAgain)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36,false).playerActive(player).playerActive(PlayerColor(1))
		.hero({10,10,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,5}})
		.resource({15,10,0},GameResID::GOLD,10);
	startWithMap(std::move(map));
	revealMap(player);
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(hero,nullptr);
	hero->setMovementPoints(2000);
	auto cb = makeCallback(player);
	horizons::HeroCampaign campaign;
	const auto first = horizons::planAdventure(*cb,*hero,campaign);
	ASSERT_TRUE(first);
	ASSERT_FALSE(first->steps.empty());
	const auto a = hero->visitablePos();
	const auto b = first->steps.front();
	campaign.crossed.emplace(a,b);
	campaign.crossed.emplace(b,a);
	EXPECT_FALSE(horizons::planAdventure(*cb,*hero,campaign));
}

TEST_F(HorizonsAdventurePlanner, shootersForecastLowerAttritionAgainstSlowMeleeThanOpposingShooters)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36,false).playerActive(player)
		.hero({14,10,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,50}})
		.monster({10,10,0},CreatureID(CreatureID::decode("core:walkingDead")),15)
		.monster({18,10,0},CreatureID::ARCHER,15);
	startWithMap(std::move(scenario));
	const auto * hero = findHeroByOwner(player);
	const auto * melee = expectAt<CGCreature>({10,10,0});
	const auto * shooters = expectAt<CGCreature>({18,10,0});
	ASSERT_TRUE(hero && melee && shooters);
	const auto slow = horizons::forecastGuard(*hero,*melee);
	const auto ranged = horizons::forecastGuard(*hero,*shooters);
	EXPECT_LT(slow.lossFactor,ranged.lossFactor);
}

TEST_F(HorizonsAdventurePlanner, residentHoldsLastTownWhenAnInvadingArmyIsTooStrong)
{
	const PlayerColor red(0), blue(1);
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36,false).playerActive(red).playerActive(blue)
		.town({15,15,0},FactionID::CASTLE,red).townGarrison({})
		.hero({15,15,0},HeroTypeID(0),red).heroGarrison({{CreatureID::ARCHER,4}})
		.hero({20,15,0},HeroTypeID(1),blue).heroGarrison({{CreatureID::ARCHER,200}})
		.resource({12,15,0},GameResID::GOLD,2000);
	startWithMap(std::move(scenario));
	revealMap(red);
	auto * hero = findHeroByOwner(red);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_NE(hero,nullptr);
	ASSERT_NE(town,nullptr);
	if(!town->getVisitingHero()) town->setVisitingHero(hero);
	ASSERT_EQ(hero->getVisitedTown(),town);
	hero->setMovementPoints(40); // out for the gold, but not back
	auto cb = makeCallback(red);
	EXPECT_FALSE(horizons::planAdventure(*cb,*hero,{}));
}

TEST_F(HorizonsAdventurePlanner, courierDeliveryPricesTheRecipientsLostMarch)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36,false).playerActive(player)
		.hero({8,8,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,4}})
		.hero({11,8,0},HeroTypeID(1),player).heroGarrison({{CreatureID::ARCHER,50}});
	startWithMap(std::move(scenario));
	auto * courier = findHeroAt({8,8,0});
	auto * receiver = findHeroAt({11,8,0});
	ASSERT_NE(courier,nullptr);
	ASSERT_NE(receiver,nullptr);
	const auto full = newHorizonsMarchLeft::fullDailyMovement(*courier);
	courier->setMovementPoints(full);
	receiver->setMovementPoints(newHorizonsMarchLeft::fullDailyMovement(*receiver));
	const auto day = gameState()->getCalendar().getCurrentDay();
	ASSERT_TRUE(horizons::planDelivery(*courier,*receiver,day,full));
	EXPECT_EQ(horizons::planDelivery(*courier,*receiver,day,0).has_value(),!newHorizonsMarchLeft::appliesTo(*receiver));
}

TEST_F(HorizonsAdventurePlanner, equalArmiesNeverMergeAsCouriersButPoolOneWayWhenEveryoneWouldRest)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36,false).playerActive(player)
		.hero({8,8,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,50}})
		.hero({11,8,0},HeroTypeID(1),player).heroGarrison({{CreatureID::ARCHER,50}});
	startWithMap(std::move(scenario));
	auto * first = findHeroAt({8,8,0});
	auto * second = findHeroAt({11,8,0});
	ASSERT_TRUE(first && second);
	ASSERT_EQ(first->getArmyStrength(),second->getArmyStrength());
	const auto day = gameState()->getCalendar().getCurrentDay();
	EXPECT_FALSE(horizons::planDelivery(*first,*second,day)) << "A courier feeds a clearly stronger army only";
	EXPECT_FALSE(horizons::planDelivery(*second,*first,day));
	const auto * donor = first->id > second->id ? first : second;
	const auto * carrier = donor == first ? second : first;
	const auto pooled = horizons::planDelivery(*donor,*carrier,day,std::nullopt,horizons::Handover::POOLING);
	ASSERT_TRUE(pooled) << "Two equal armies that would both rest become one";
	EXPECT_GT(pooled->value,0);
	EXPECT_FALSE(horizons::planDelivery(*carrier,*donor,day,std::nullopt,horizons::Handover::POOLING))
		<< "Only one of them gives, or they would trade armies back and forth";
	// Day's March: the carrier would rest anyway, so a tired donor does not cancel the pooling.
	EXPECT_TRUE(horizons::planDelivery(*donor,*carrier,day,0,horizons::Handover::POOLING));
}

namespace
{
class HorizonsCappedPlanner : public TinyMapGameTest
{
	Services * gameServices() override { return LIBRARY; }
	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.leadershipMode = LeadershipMode::HARD;
	}
};
}

TEST_F(HorizonsCappedPlanner, poolingGivesTheCarrierOnlyWhatItsStackLimitsAdmit)
{
	namespace hard = newHorizonsHeroes::hardLeadership;
	const PlayerColor player(0);
	const CreatureID cavalier(CreatureID::decode("core:cavalier"));
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	// The carrier's seven slots are taken, so Archers can only join its Archers.
	scenario.size(36,false).playerActive(player)
		.hero({8,8,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,300}})
		.hero({11,8,0},HeroTypeID(1),player).heroGarrison({{CreatureID::ARCHER,2},{cavalier,40},
			{CreatureID(CreatureID::decode("core:pikeman")),1},{CreatureID(CreatureID::decode("core:griffin")),1},
			{CreatureID(CreatureID::decode("core:swordsman")),1},{CreatureID(CreatureID::decode("core:monk")),1},
			{CreatureID(CreatureID::decode("core:angel")),1}});
	startWithMap(std::move(scenario));
	auto * donor = findHeroAt({8,8,0});
	auto * carrier = findHeroAt({11,8,0});
	ASSERT_TRUE(donor && carrier);
	ASSERT_TRUE(hard::active(*carrier));
	ASSERT_EQ(carrier->stacksCount(),7);
	ASSERT_TRUE(horizons::poolsInto(*donor,*carrier));
	const auto limit = hard::maximum(*carrier,CreatureID::ARCHER,hard::slotsOf(*carrier));
	ASSERT_GT(limit,2);
	ASSERT_LT(limit,300) << "The scenario must offer more Archers than the carrier may command";
	const auto pooled = horizons::planDelivery(*donor,*carrier,gameState()->getCalendar().getCurrentDay(),
		std::nullopt,horizons::Handover::POOLING);
	ASSERT_TRUE(pooled);
	const double archer = CreatureID(CreatureID::ARCHER).toCreature()->getAIValue();
	EXPECT_DOUBLE_EQ(pooled->value,static_cast<double>(limit - 2) * archer) << "Up to the Archers' limit and not one more";
	EXPECT_TRUE(horizons::hasRoomForPaidJoiners(*carrier,CreatureID::ARCHER,limit - 2));
	EXPECT_FALSE(horizons::hasRoomForPaidJoiners(*carrier,CreatureID::ARCHER,limit - 1)) << "They come whole or not at all";
	EXPECT_FALSE(horizons::hasRoomForPaidJoiners(*carrier,CreatureID::SKELETON,1)) << "All slots are taken";
}

TEST_F(HorizonsCappedPlanner, creaturesOverTheLimitAreNoStrength)
{
	namespace hard = newHorizonsHeroes::hardLeadership;
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36,false).playerActive(player).playerActive(PlayerColor(1))
		.hero({8,8,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,1}})
		.monster({14,8,0},CreatureID::SKELETON,100);
	startWithMap(std::move(scenario));
	auto * hero = findHeroAt({8,8,0});
	ASSERT_TRUE(hero);
	const auto limit = static_cast<int>(hard::maximum(*hero,CreatureID::ARCHER,hard::slotsOf(*hero)));
	const auto * guard = dynamic_cast<const CGCreature *>(gameState()->getMap().getObjects<CGCreature>().front());
	ASSERT_TRUE(guard);
	hero->setStackCount(SlotID(0),limit);
	const double strength = horizons::fieldStrength(*hero);
	const double losses = horizons::forecastGuard(*hero,*guard).lossFactor;
	hero->setStackCount(SlotID(0),limit + 200);
	ASSERT_EQ(static_cast<int>(hard::maximum(*hero,CreatureID::ARCHER,hard::slotsOf(*hero))),limit);
	EXPECT_DOUBLE_EQ(horizons::fieldStrength(*hero),strength);
	EXPECT_DOUBLE_EQ(horizons::forecastGuard(*hero,*guard).lossFactor,losses);
}

TEST(HorizonsTownEconomy, hallUpgradesAndTheirRequirementsAreBuiltFirst)
{
	const int dwelling = horizons::buildingPriority(BuildingID::DWELL_LVL_7,false);
	EXPECT_GT(horizons::buildingPriority(BuildingID::CITY_HALL,true),horizons::buildingPriority(BuildingID::TAVERN,false));
	EXPECT_GT(horizons::buildingPriority(BuildingID::MARKETPLACE,true),dwelling) << "A City Hall requirement outranks a dwelling";
	EXPECT_LT(horizons::buildingPriority(BuildingID::MARKETPLACE,false),dwelling);
	EXPECT_GT(horizons::buildingPriority(BuildingID::CAPITOL,true),horizons::buildingPriority(BuildingID::CASTLE,true));
}

TEST(HorizonsTownEconomy, recruitmentLeavesTheGoldOfANearHallUpgrade)
{
	const auto days = static_cast<int>(horizons::playLevel(EComputerPlay::KING).hallDays);
	ASSERT_GE(days,1);
	EXPECT_EQ(horizons::treasuryReserve(5000,5000,4000,1000,days),5000) << "One day short: keep the price";
	EXPECT_EQ(horizons::treasuryReserve(5000,5000,9000,1000,days),5000) << "Affordable but not yet built today";
	EXPECT_EQ(horizons::treasuryReserve(5000,2000 + 1000 * (days + 1),2000,1000,days),0)
		<< "The hall and what it still requires are further away than that: dwellings and the army come first";
	EXPECT_EQ(horizons::treasuryReserve(0,0,2000,1000,days),0);
}

TEST(HorizonsTownEconomy, aHireIsWorthItsTroopsItsWalkingAndAnEmptyOffice)
{
	const auto & settings = horizons::adventureSettings();
	const double walking = settings.goals.horizonDays * settings.heroes.dayWorth;
	EXPECT_DOUBLE_EQ(horizons::hireWorth(1200,1,false),1200 + walking);
	EXPECT_DOUBLE_EQ(horizons::hireWorth(1200,1,true),1200 + walking + settings.heroes.seatWorth);
	EXPECT_LT(horizons::hireWorth(1200,6,false),horizons::hireWorth(1200,2,false)) << "each further hero finds less to do";
}

TEST(HorizonsTownEconomy, theWantedNumberOfHeroesGrowsWithTheDaysAndTheTowns)
{
	horizons::PlayLevel level = horizons::playLevel(EComputerPlay::KING);
	level.heroTargets = {{1,2},{7,4}};
	level.heroesPerTown = 1;
	EXPECT_EQ(level.heroTarget(1,1),2);
	EXPECT_EQ(level.heroTarget(6,1),2);
	EXPECT_EQ(level.heroTarget(7,1),4);
	EXPECT_EQ(level.heroTarget(30,3),6);
}

TEST_F(HorizonsCappedPlanner, theHeroWhoMayCommandMoreReceivesTheArmy)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
	scenario.size(36,false).playerActive(player)
		.hero({8,8,0},HeroTypeID(0),player).heroGarrison({{CreatureID::ARCHER,2}})
		.hero({11,8,0},HeroTypeID(8),player).heroGarrison({{CreatureID::ARCHER,9}});
	startWithMap(std::move(scenario));
	auto * knight = findHeroAt({8,8,0});
	auto * cleric = findHeroAt({11,8,0});
	ASSERT_TRUE(knight && cleric);
	ASSERT_GT(horizons::commandCapacity(*knight),horizons::commandCapacity(*cleric));
	EXPECT_TRUE(horizons::poolsInto(*cleric,*knight)) << "even though the cleric's army is the larger one";
	EXPECT_FALSE(horizons::poolsInto(*knight,*cleric));
	EXPECT_TRUE(horizons::planDelivery(*cleric,*knight,gameState()->getCalendar().getCurrentDay(),
		std::nullopt,horizons::Handover::POOLING));
}

TEST(HorizonsRewards, aChoiceOfRewardsGoesToTheDearerOne)
{
	const std::vector<Component> chest{Component(ComponentType::RESOURCE,GameResID(GameResID::GOLD),1500), Component(ComponentType::EXPERIENCE,1000)};
	EXPECT_EQ(horizons::chooseReward(chest,3,1),2);
	EXPECT_EQ(horizons::chooseReward(chest,1,1),1);
	EXPECT_EQ(horizons::chooseReward({},3,1),0) << "nothing offered: the answer that declines";
	EXPECT_EQ(horizons::chooseReward({Component(ComponentType::ARTIFACT,ArtifactID(7))},3,1),1) << "an offer without a price is still taken";
}

TEST(HorizonsAdventureStakes, conquestIsWorthMoreTheLargerTheBeatenArmy)
{
	// The review's case: 200k against a 100k hero predicts a 78k loss, weighted 0.8 in the score.
	EXPECT_LT(14000, 0.8 * 78000) << "The old constant reward refused this winning fight";
	EXPECT_GT(horizons::conquestReward(14000,125000), 0.8 * 78000);
	EXPECT_DOUBLE_EQ(horizons::conquestReward(20000,0), 20000) << "An empty town keeps its base value";
}

TEST(HorizonsAdventureStakes, aVeteranEnemyHeroCountsForMoreThanANovice)
{
	const auto & fights = horizons::adventureSettings().fights;
	EXPECT_DOUBLE_EQ(horizons::enemyHeroFactor(1), fights.heroFactor);
	EXPECT_GT(horizons::enemyHeroFactor(15), horizons::enemyHeroFactor(5));
	EXPECT_DOUBLE_EQ(horizons::enemyHeroFactor(1000), fights.heroFactorLimit);
}

namespace
{
ResourceSet stock(int wood, int ore, int gems, int gold)
{
	ResourceSet result;
	result[GameResID::WOOD] = wood;
	result[GameResID::ORE] = ore;
	result[GameResID::GEMS] = gems;
	result[GameResID::GOLD] = gold;
	return result;
}
/// A treasury is sized by the game's resource types, so these tests need the game library.
using HorizonsMarketplace = vcmiTestData::OriginalDataTest;
const std::vector<GameResID> marketGoods{GameResID::WOOD, GameResID::ORE, GameResID::GEMS, GameResID::GOLD};
/// One marketplace: ten of a common resource, five gems or 2500 gold for one wood or ore.
std::optional<horizons::MarketRate> singleMarket(GameResID sell, GameResID buy)
{
	if(buy == GameResID::GOLD || buy == GameResID::GEMS)
		return std::nullopt;
	if(sell == GameResID::GOLD)
		return horizons::MarketRate{2500, 1};
	return horizons::MarketRate{sell == GameResID::GEMS ? 5 : 10, 1};
}
int bought(const std::vector<horizons::Exchange> & plan, GameResID resource)
{
	int total = 0;
	for(const auto & step : plan)
		total += step.buy == resource ? step.received : 0;
	return total;
}
int sold(const std::vector<horizons::Exchange> & plan, GameResID resource)
{
	int total = 0;
	for(const auto & step : plan)
		total += step.sell == resource ? step.units : 0;
	return total;
}
}

TEST_F(HorizonsMarketplace, onlyTheShortfallIsBoughtAndTheBuildingsOwnStockIsNotSold)
{
	// The structure costs ten wood, ten ore and 5000 gold; two wood are in the treasury.
	const auto plan = horizons::planExchanges(stock(2,80,0,10000), stock(10,10,0,5000), {}, marketGoods, singleMarket);
	EXPECT_EQ(bought(plan,GameResID::WOOD), 8) << "exactly the eight missing wood";
	EXPECT_EQ(sold(plan,GameResID::ORE), 70) << "the ten ore the structure needs stay";
	EXPECT_EQ(sold(plan,GameResID::GOLD), 2500) << "gold covers the wood the ore could not";
	EXPECT_EQ(bought(plan,GameResID::ORE), 0);
}

TEST_F(HorizonsMarketplace, nothingIsTradedWhenTheStructureIsAlreadyPayable)
{
	EXPECT_TRUE(horizons::planExchanges(stock(10,80,0,10000), stock(10,10,0,5000), {}, marketGoods, singleMarket).empty());
}

TEST_F(HorizonsMarketplace, stockAnotherPlannedStructureNeedsIsNeverSold)
{
	// Another open structure counts on sixty of the ore and the hall reserve on 5000 gold.
	const auto keep = stock(0,60,0,5000);
	EXPECT_TRUE(horizons::planExchanges(stock(2,80,0,10000), stock(10,10,0,5000), keep, marketGoods, singleMarket).empty())
		<< "ten spare ore buy one wood of eight: a partial purchase is not made";
	const auto plan = horizons::planExchanges(stock(2,80,35,10000), stock(10,10,0,5000), keep, marketGoods, singleMarket);
	EXPECT_EQ(bought(plan,GameResID::WOOD), 8);
	EXPECT_EQ(sold(plan,GameResID::ORE), 10) << "only the ore beyond both structures";
	EXPECT_EQ(sold(plan,GameResID::GEMS), 35);
	EXPECT_EQ(sold(plan,GameResID::GOLD), 0) << "the reserved gold stays";
}

TEST_F(HorizonsMarketplace, aPartIsTradedOnlyForWhatIsSavedFor)
{
	// Thirty spare ore buy three of the eight wood.
	const auto treasury = stock(2,40,0,5000);
	const auto cost = stock(10,10,0,5000);
	EXPECT_TRUE(horizons::planExchanges(treasury, cost, {}, marketGoods, singleMarket).empty());
	const auto plan = horizons::planExchanges(treasury, cost, {}, marketGoods, singleMarket, true);
	EXPECT_EQ(bought(plan,GameResID::WOOD), 3);
	EXPECT_EQ(sold(plan,GameResID::ORE), 30);
	EXPECT_EQ(sold(plan,GameResID::GOLD), 0) << "the gold is part of the price";
}

TEST_F(HorizonsMarketplace, savingLeavesWhatIncomeBringsInTime)
{
	const auto income = stock(1,0,0,1000);
	const auto bill = [&](int) { return stock(5,10,0,6000); };
	const auto never = [](const ResourceSet &, const ResourceSet &) { return false; };
	EXPECT_EQ(horizons::firstPayableDay(stock(2,10,0,2000), income, 1, 10, bill, never), 4) << "4000 gold are missing";
	EXPECT_EQ(horizons::firstPayableDay(stock(2,10,0,9000), income, 0, 10, bill, never), 3) << "three wood are missing";
	EXPECT_FALSE(horizons::firstPayableDay(stock(2,10,0,2000), income, 1, 3, bill, never));
	EXPECT_FALSE(horizons::firstPayableDay(stock(2,9,0,2000), income, 1, 10, bill, never)) << "nothing brings ore";
	const auto held = horizons::heldBack(stock(5,10,0,6000), income, 4);
	EXPECT_EQ(held[GameResID::WOOD], 1);
	EXPECT_EQ(held[GameResID::ORE], 10);
	EXPECT_EQ(held[GameResID::GOLD], 2000);
}

TEST_F(HorizonsMarketplace, spareStockIsSoldForMissingGold)
{
	EXPECT_TRUE(horizons::planExchanges(stock(10,200,0,4000), stock(10,10,0,5000), {}, marketGoods, singleMarket).empty())
		<< "this market does not sell gold";
	const auto forGold = [](GameResID, GameResID buy) -> std::optional<horizons::MarketRate>
	{
		return buy == GameResID::GOLD ? std::optional(horizons::MarketRate{1, 25}) : std::nullopt;
	};
	const auto plan = horizons::planExchanges(stock(10,200,0,4000), stock(10,10,0,5000), {}, marketGoods, forGold);
	EXPECT_EQ(sold(plan,GameResID::ORE), 40);
	EXPECT_EQ(bought(plan,GameResID::GOLD), 1000);
	EXPECT_TRUE(horizons::planExchanges(stock(10,200,0,4000), stock(10,10,0,5000), stock(0,170,0,0), marketGoods, forGold).empty())
		<< "twenty ore beyond both structures do not pay for it";
}

TEST_F(HorizonsMarketplace, withoutAQuoteThereIsNoTrade)
{
	const auto closed = [](GameResID, GameResID) -> std::optional<horizons::MarketRate> { return std::nullopt; };
	EXPECT_TRUE(horizons::planExchanges(stock(2,80,0,10000), stock(10,10,0,5000), {}, marketGoods, closed).empty());
}

TEST_F(HorizonsMarketplace, afterTheTradeThereIsNothingLeftToTradeBack)
{
	auto treasury = stock(2,80,0,10000);
	const auto cost = stock(10,10,0,5000);
	for(const auto & step : horizons::planExchanges(treasury, cost, {}, marketGoods, singleMarket))
	{
		treasury[step.sell] -= step.units;
		treasury[step.buy] += step.received;
	}
	EXPECT_TRUE(treasury.canAfford(cost));
	EXPECT_TRUE(horizons::planExchanges(treasury, cost, {}, marketGoods, singleMarket).empty());
	// The wood just bought is the structure's own: no later plan may sell it for the ore of another one.
	EXPECT_TRUE(horizons::planExchanges(treasury, stock(0,40,0,1000), cost, marketGoods, singleMarket).empty());
}
