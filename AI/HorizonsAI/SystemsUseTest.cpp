/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "ArmyRefit.h"
#include "Artifacts.h"
#include "Caravans.h"
#include "RewardRows.h"
#include "Strategy.h"
#include "TownVisits.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../../test/mock/GameHandlerTestServer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/IClient.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownBuildingInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
const PlayerColor owner(0), opponent(1);

/// Carries the controller's requests to a simulation of their own game.
class Authority final : public IClient
{
	CGameHandler & server;
	int nextRequest = 10;
public:
	explicit Authority(CGameHandler & handler) : server(handler) {}
	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &, const BattleStateInfoForRetreat &) override { return {}; }
	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		auto packet = CMemorySerializer::deepCopy(request);
		packet->player = player;
		packet->requestID = ++nextRequest;
		server.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, *packet);
		return nextRequest;
	}
};

class HorizonsSystemsUse : public TinyMapGameTest
{
protected:
	std::unique_ptr<GameHandlerTestServer> host;
	std::unique_ptr<CGameHandler> handler;
	std::unique_ptr<Authority> authority;

	Services * gameServices() override { return LIBRARY; }

	std::shared_ptr<CCallback> play(TinyH3M::TinyH3MBuilder scenario)
	{
		startWithMap(std::move(scenario));
		revealMap(owner);
		host = std::make_unique<GameHandlerTestServer>(gameState(), owner);
		handler = std::make_unique<CGameHandler>(*host, gameState());
		handler->turnOrder->addPlayer(owner);
		handler->turnOrder->addPlayer(opponent);
		handler->turnOrder->onGameStarted();
		authority = std::make_unique<Authority>(*handler);
		return makeCallback(owner, authority.get());
	}

	void enter(CGTownInstance & town, CGHeroInstance & hero)
	{
		ChangeObjPos placement;
		placement.objid = hero.id;
		placement.nPos = town.visitablePos();
		placement.initiator = owner;
		gameState()->apply(placement);
		town.setVisitingHero(&hero);
	}

	/// Two own towns a long way apart, the second full of archers.
	TinyH3M::TinyH3MBuilder realm(FactionID faction = FactionID::CASTLE)
	{
		TinyH3M::TinyH3MBuilder scenario(EMapFormat::SOD);
		scenario.size(72, false).playerActive(owner).playerActive(opponent)
			.town({8, 10, 0}, faction, owner).townGarrison({})
			.town({50, 10, 0}, FactionID::CASTLE, owner).townGarrison({{CreatureID::ARCHER, 60}})
			.town({68, 68, 0}, FactionID::CASTLE, opponent).townGarrison({{CreatureID::ARCHER, 100}})
			.hero({12, 14, 0}, HeroTypeID(0), owner).heroGarrison({{CreatureID::ARCHER, 40}});
		return scenario;
	}
};
}

TEST_F(HorizonsSystemsUse, aDistantGarrisonTravelsToTheTownNextToTheLeadingHero)
{
	const auto cb = play(realm());
	const auto * closer = expectAt<CGTownInstance>({8, 10, 0});
	const auto * distant = expectAt<CGTownInstance>({50, 10, 0});
	ASSERT_TRUE(cb->caravansEnabled());
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_EQ(horizons::musterTown(*cb, strategy), closer->id);
	std::set<std::pair<ObjectInstanceID,int>> attempts;
	ASSERT_TRUE(horizons::sendCaravan(*cb, strategy, attempts, 0));
	const auto active = cb->getActiveCaravans();
	ASSERT_EQ(active.size(), 1u);
	EXPECT_EQ(active.front()->origin, distant->id);
	EXPECT_EQ(active.front()->destination, closer->id);
	strategy.forgetRoutes();
	EXPECT_FALSE(horizons::sendCaravan(*cb, strategy, attempts, 0)) << "one a day from each place, and nothing is left";
}

TEST_F(HorizonsSystemsUse, aLeadingHeroNearBothTownsFetchesTheTroopsItself)
{
	auto scenario = realm();
	scenario.town({8, 22, 0}, FactionID::CASTLE, owner).townGarrison({{CreatureID::ARCHER, 60}});
	const auto cb = play(std::move(scenario));
	const auto * closer = expectAt<CGTownInstance>({8, 22, 0});
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	std::set<std::pair<ObjectInstanceID,int>> attempts;
	while(horizons::sendCaravan(*cb, strategy, attempts, 0))
		strategy.forgetRoutes();
	for(const auto * caravan : cb->getActiveCaravans())
		EXPECT_NE(caravan->origin, closer->id);
}

TEST_F(HorizonsSystemsUse, aHallThatTrainsHeroesIsWorthAVisitOnce)
{
	const auto cb = play(realm(FactionID::STRONGHOLD));
	auto * town = expectAt<CGTownInstance>({8, 10, 0});
	const auto * hero = findHeroByOwner(owner);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const double before = horizons::visitWorth(*town, *hero, strategy);
	town->addBuilding(BuildingID::SPECIAL_4);
	auto & hall = *town->rewardableBuildings.at(BuildingID::SPECIAL_4);
	const double worth = horizons::visitWorth(*town, *hero, strategy) - before;
	EXPECT_NEAR(worth, horizons::adventureSettings().visits.primaryPoint * 5, 0.01) << "five points of Attack";
	hall.setProperty(ObjProperty::VISITORS, ObjPropertyID(hero->id));
	EXPECT_NEAR(horizons::visitWorth(*town, *hero, strategy), before, 0.01);
}

TEST_F(HorizonsSystemsUse, aBuildingThatWaitsToBeAskedIsEnteredOnceAWeek)
{
	const auto cb = play(realm(FactionID::TOWER));
	auto * town = expectAt<CGTownInstance>({8, 10, 0});
	auto * hero = findHeroByOwner(owner);
	enter(*town, *hero);
	town->addBuilding(BuildingID::SPECIAL_4);
	ASSERT_TRUE(town->getTown()->buildings.at(BuildingID::SPECIAL_4)->manualHeroVisit);
	std::set<std::pair<ObjectInstanceID,int>> attempts;
	EXPECT_TRUE(horizons::useBuilding(*cb, *town, attempts));
	EXPECT_TRUE(town->rewardableBuildings.at(BuildingID::SPECIAL_4)->wasVisited(hero));
	attempts.clear();
	EXPECT_FALSE(horizons::useBuilding(*cb, *town, attempts));
}

TEST_F(HorizonsSystemsUse, theDearerArtifactIsPutOnAndTheCheaperOneIsNot)
{
	const auto cb = play(realm().hero({14, 14, 0}, HeroTypeID(1), owner).heroGarrison({{CreatureID::ARCHER, 1}}));
	auto * wearer = findHeroAt({12, 14, 0});
	auto * courier = findHeroAt({14, 14, 0});
	ASSERT_TRUE(wearer && courier);
	const ArtifactID good(11), poor(7); // Two weapons of the original game: Red Dragon Flame Tongue and Centaur Axe.
	ASSERT_GT(good.toArtifact()->getPrice(), poor.toArtifact()->getPrice());
	const auto give = [&](CGHeroInstance & hero, ArtifactID id, ArtifactPosition slot)
	{
		hero.putArtifact(slot, gameState()->createArtifact(id));
	};
	// A hero may begin the game with an artifact, and then the plan would hold that one as well.
	for(auto * hero : {wearer, courier})
	{
		while(!hero->artifactsInBackpack.empty())
			hero->removeArtifact(ArtifactPosition(ArtifactPosition::BACKPACK_START));
		for(const auto slot : ArtifactUtils::commonWornSlots())
			if(hero->getArt(slot))
				hero->removeArtifact(slot);
	}
	give(*wearer, poor, ArtifactPosition::RIGHT_HAND);
	give(*courier, good, ArtifactPosition::RIGHT_HAND);
	const auto plan = horizons::planArtifacts(*wearer, courier);
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan.front().owner, courier->id);
	EXPECT_EQ(plan.front().slot, ArtifactPosition(ArtifactPosition::RIGHT_HAND));
	EXPECT_EQ(plan.front().gain, good.toArtifact()->getPrice() - poor.toArtifact()->getPrice());
	EXPECT_TRUE(horizons::planArtifacts(*courier, wearer).empty());
}

TEST_F(HorizonsSystemsUse, anEscortWithAnArmyOfItsOwnLeavesTheTroopsToTheTown)
{
	const auto cb = play(realm().hero({48, 14, 0}, HeroTypeID(1), owner).heroGarrison({{CreatureID::ARCHER, 1}}));
	auto * escort = findHeroAt({48, 14, 0});
	const auto * distant = expectAt<CGTownInstance>({50, 10, 0});
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	EXPECT_GT(horizons::reinforcementValue(*cb, *distant, *escort, strategy), 0) << "it still needs an army to walk about with";
	EXPECT_GT(strategy.troopRoom(*cb, *findHeroAt({12, 14, 0})), 1000000);
	EXPECT_GT(strategy.troopRoom(*cb, *escort), 1000000) << "the town holds enough for a second army";
	findHeroAt({12, 14, 0})->setStackCount(SlotID(0), 400);
	escort->setStackCount(SlotID(0), 20);
	strategy.reconsider(*cb);
	EXPECT_EQ(horizons::reinforcementValue(*cb, *distant, *escort, strategy), 0);
	const double room = strategy.troopRoom(*cb, *escort);
	EXPECT_LT(room, 0);
	EXPECT_NEAR(strategy.stationWorth(*cb, *escort, *distant), -room * horizons::adventureSettings().heroes.stationShare, 1);
}

TEST_F(HorizonsSystemsUse, anEscortStationsWhatItCarriesTooMuchAndTakesNoMoreBack)
{
	const auto cb = play(realm().hero({48, 14, 0}, HeroTypeID(1), owner).heroGarrison({{CreatureID::ARCHER, 30}, {CreatureID(0), 10}}));
	auto * escort = findHeroAt({48, 14, 0});
	auto * distant = expectAt<CGTownInstance>({50, 10, 0});
	enter(*distant, *escort);
	findHeroAt({12, 14, 0})->setStackCount(SlotID(0), 400);
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const double before = strategy.troopRoom(*cb, *escort);
	ASSERT_LT(before, 0);
	std::set<std::pair<ObjectInstanceID,int>> attempts;
	ASSERT_TRUE(horizons::stationTroops(*cb, *distant, attempts, -before));
	EXPECT_EQ(distant->getStackCount(SlotID(0)), 90) << "the strongest stack joins its own kind";
	EXPECT_EQ(escort->stacksCount(), 1);
	const double room = strategy.troopRoom(*cb, *escort);
	ASSERT_GT(room, 0);
	double gain = 0;
	for(const auto & refit : horizons::planRefits(*cb, *distant, *escort, 0, room))
		gain += refit.gain;
	EXPECT_GT(gain, 0);
	EXPECT_LE(gain, room);
}

TEST_F(HorizonsSystemsUse, anEscortWithNothingToDoGoesHome)
{
	const auto cb = play(realm().hero({44, 14, 0}, HeroTypeID(1), owner).heroGarrison({{CreatureID::ARCHER, 1}}));
	auto * distant = expectAt<CGTownInstance>({50, 10, 0});
	distant->clearSlots();
	horizons::Strategy strategy;
	strategy.reconsider(*cb);
	const auto advance = horizons::planAdventure(*cb, *findHeroAt({44, 14, 0}), {}, strategy);
	ASSERT_TRUE(advance);
	EXPECT_EQ(advance->objective.object, distant->id);
}
