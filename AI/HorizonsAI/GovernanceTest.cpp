/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "Governance.h"
#include "AdventurePlanner.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../../test/mock/GameHandlerTestServer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/IClient.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
const PlayerColor owner(0), opponent(1);
class GovernorAuthority final : public IClient
{
	CGameHandler & server;
	int nextRequest = 10;
public:
	explicit GovernorAuthority(CGameHandler & handler) : server(handler) {}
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
class HorizonsGovernance : public TinyMapGameTest
{
	Services * gameServices() override { return LIBRARY; }
};

TEST_F(HorizonsGovernance, visitingInfantryCommanderBuysTheLocalCartAndTent)
{
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36).playerActive(owner).playerActive(opponent)
		.town({8,10,0}, FactionID::CASTLE, owner).townGarrison({})
		.hero({18,18,0}, HeroTypeID(HeroTypeID::decode("core:sorsha")), owner)
		.heroGarrison({{CreatureID(CreatureID::decode("core:swordsman")), 60}})
		.town({31,31,0}, FactionID::CASTLE, opponent).townGarrison({});
	startWithMap(std::move(map));
	auto * hero = findHeroByOwner(owner);
	auto * town = expectAt<CGTownInstance>({8,10,0});
	ASSERT_TRUE(hero && town);
	town->addBuilding(BuildingID::BLACKSMITH);
	ChangeObjPos placement;
	placement.objid = hero->id;
	placement.nPos = town->visitablePos();
	placement.initiator = owner;
	gameState()->apply(placement);
	town->setVisitingHero(hero);
	GameHandlerTestServer host(gameState(), owner);
	CGameHandler handler(host, gameState());
	handler.turnOrder->addPlayer(owner);
	handler.turnOrder->addPlayer(opponent);
	handler.turnOrder->onGameStarted();
	GovernorAuthority authority(handler);
	auto callback = makeCallback(owner, &authority);
	grantResources(owner, GameResID::GOLD, 20000);
	ASSERT_FALSE(hero->getArt(ArtifactPosition::MACH2));
	ASSERT_FALSE(hero->getArt(ArtifactPosition::MACH3));
	const auto gold = callback->getResourceAmount(GameResID::GOLD);
	std::set<std::pair<ObjectInstanceID,int>> attempts;
	for(int action = 0; action < 10 && (!hero->getArt(ArtifactPosition::MACH2) || !hero->getArt(ArtifactPosition::MACH3)); ++action)
		ASSERT_TRUE(horizons::developTowns(*callback, attempts));
	EXPECT_EQ(newHorizonsEquipment::manufacture(hero, ArtifactPosition::MACH2), FactionID::CASTLE);
	EXPECT_EQ(newHorizonsEquipment::manufacture(hero, ArtifactPosition::MACH3), FactionID::CASTLE);
	EXPECT_LT(callback->getResourceAmount(GameResID::GOLD), gold);
}

/// A Rampart Cart helps shooters only. Both heroes lead Orcs; under Jabarkas they may not shoot.
TEST_F(HorizonsGovernance, aCartForShootersIsNotBoughtForOrcsThatMayNotShoot)
{
	for(const auto * name : {"core:jabarkas", "core:cragHack"})
	{
		SCOPED_TRACE(name);
		TearDown();
		SetUp();
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36).playerActive(owner).playerActive(opponent)
			.town({8,10,0}, FactionID::RAMPART, owner).townGarrison({})
			.hero({18,18,0}, HeroTypeID(HeroTypeID::decode(name)), owner).heroGarrison({{CreatureID(88), 60}})
			.town({31,31,0}, FactionID::CASTLE, opponent).townGarrison({});
		startWithMap(std::move(map));
		auto * hero = findHeroByOwner(owner);
		auto * town = expectAt<CGTownInstance>({8,10,0});
		ASSERT_TRUE(hero && town);
		town->addBuilding(BuildingID::BLACKSMITH);
		ChangeObjPos placement;
		placement.objid = hero->id;
		placement.nPos = town->visitablePos();
		placement.initiator = owner;
		gameState()->apply(placement);
		town->setVisitingHero(hero);
		GameHandlerTestServer host(gameState(), owner);
		CGameHandler handler(host, gameState());
		handler.turnOrder->addPlayer(owner);
		handler.turnOrder->addPlayer(opponent);
		handler.turnOrder->onGameStarted();
		GovernorAuthority authority(handler);
		auto callback = makeCallback(owner, &authority);
		grantResources(owner, GameResID::GOLD, 20000);
		std::set<std::pair<ObjectInstanceID,int>> attempts;
		for(int action = 0; action < 20 && horizons::developTowns(*callback, attempts); ++action);
		EXPECT_TRUE(hero->getArt(ArtifactPosition::MACH3)) << "the Tent helps every army";
		EXPECT_EQ(hero->getArt(ArtifactPosition::MACH2) != nullptr, std::string(name) == "core:cragHack");
	}
}

TEST_F(HorizonsGovernance, spareResidentReceivesOfficeAndAnAffordableProject)
{
	overrideSettingBeforeInit(EGameSettings::TOWNS_GOVERNORS, true);
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36).playerActive(owner).playerActive(opponent)
		.town({8,10,0}, FactionID::TOWER, owner).townGarrison({})
		.mine({11,10,0}, MapObjectSubID(2), owner)
		.town({31,31,0}, FactionID::CASTLE, opponent).townGarrison({})
		.hero({25,25,0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), owner).heroGarrison({{CreatureID::ARCHER, 60}})
		.hero({25,28,0}, HeroTypeID(HeroTypeID::decode("core:neela")), owner).heroGarrison({{CreatureID::ARCHER, 1}});
	startWithMap(std::move(map));
	auto * town = expectAt<CGTownInstance>({8,10,0});
	auto * resident = findHeroAt({25,28,0});
	ASSERT_TRUE(town && resident);
	ChangeObjPos placement;
	placement.objid = resident->id;
	placement.nPos = town->visitablePos();
	placement.initiator = owner;
	gameState()->apply(placement);
	town->setVisitingHero(resident);
	GameHandlerTestServer host(gameState(), owner);
	CGameHandler handler(host, gameState());
	handler.turnOrder->addPlayer(owner);
	handler.turnOrder->addPlayer(opponent);
	handler.turnOrder->onGameStarted();
	GovernorAuthority authority(handler);
	auto callback = makeCallback(owner, &authority);
	for(const auto resource : {GameResID::GOLD, GameResID::WOOD, GameResID::ORE})
		grantResources(owner, resource, 10000);
	ASSERT_EQ(horizons::administerGovernors(*callback), 11);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), resident);
	ASSERT_EQ(horizons::administerGovernors(*callback), 12);
	EXPECT_FALSE(callback->getGovernorProject(town->id).empty());
	EXPECT_FALSE(horizons::administerGovernors(*callback));
}
}

namespace
{
/// Forwards every request to the simulation except the trades it is told to refuse, and records them.
class MarketAuthority final : public IClient
{
	CGameHandler & server;
	int nextRequest = 10;
public:
	bool refuseTrades = false;
	std::vector<TradeOnMarketplace> trades;
	explicit MarketAuthority(CGameHandler & handler) : server(handler) {}
	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &, const BattleStateInfoForRetreat &) override { return {}; }
	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		const auto * trade = dynamic_cast<const TradeOnMarketplace *>(&request);
		if(trade)
			trades.push_back(*trade);
		if(trade && refuseTrades)
			return ++nextRequest;
		auto packet = CMemorySerializer::deepCopy(request);
		packet->player = player;
		packet->requestID = ++nextRequest;
		server.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, *packet);
		return nextRequest;
	}
};

class HorizonsMarketTrade : public TinyMapGameTest
{
	Services * gameServices() override { return LIBRARY; }
protected:
	CGTownInstance * town = nullptr;
	void start(bool marketplace)
	{
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36).playerActive(owner).playerActive(opponent)
			.town({8,10,0}, FactionID::CASTLE, owner).townGarrison({})
			.town({31,31,0}, FactionID::CASTLE, opponent).townGarrison({});
		startWithMap(std::move(map));
		town = expectAt<CGTownInstance>({8,10,0});
		ASSERT_TRUE(town);
		// With the Town Hall standing, the City Hall's requirements lead the build order.
		town->addBuilding(BuildingID::TAVERN);
		town->addBuilding(BuildingID::TOWN_HALL);
		if(marketplace)
			town->addBuilding(BuildingID::MARKETPLACE);
		ASSERT_EQ(town->allowsTrade(EMarketMode::RESOURCE_RESOURCE), marketplace);
		// Plenty of gold and ore, no wood: whatever the town wants next lacks wood alone.
		for(const auto resource : {GameResID::WOOD, GameResID::MERCURY, GameResID::ORE, GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS, GameResID::GOLD})
			grantResources(owner, resource, -gameState()->getPlayerState(owner)->resources[resource]);
		grantResources(owner, GameResID::ORE, 400);
		grantResources(owner, GameResID::GOLD, 30000);
	}
	int have(GameResID resource) const { return gameState()->getPlayerState(owner)->resources[resource]; }
	/// Runs the town decisions of one turn and returns how many structures the town gained.
	size_t developFor(MarketAuthority & authority)
	{
		const auto before = town->getBuildings().size();
		auto callback = makeCallback(owner, &authority);
		std::set<std::pair<ObjectInstanceID,int>> attempts;
		for(int action = 0; action < 20 && horizons::developTowns(*callback, attempts); ++action);
		return town->getBuildings().size() - before;
	}
};
}

TEST_F(HorizonsMarketTrade, aStructureShortOfWoodIsTradedForAtTheOwnMarketplaceAndBuilt)
{
	ASSERT_NO_FATAL_FAILURE(start(true));
	GameHandlerTestServer host(gameState(), owner);
	CGameHandler handler(host, gameState());
	handler.turnOrder->addPlayer(owner);
	handler.turnOrder->addPlayer(opponent);
	handler.turnOrder->onGameStarted();
	MarketAuthority authority(handler);
	EXPECT_EQ(developFor(authority), 1u) << "the traded-for structure is built in the same turn";
	ASSERT_FALSE(authority.trades.empty());
	for(const auto & trade : authority.trades)
	{
		EXPECT_EQ(trade.marketId, town->id);
		EXPECT_EQ(trade.mode, EMarketMode::RESOURCE_RESOURCE);
		ASSERT_EQ(trade.r2.size(), 1u);
		EXPECT_EQ(trade.r2.front().as<GameResID>(), GameResID(GameResID::WOOD));
	}
	EXPECT_EQ(have(GameResID::WOOD), 0) << "exactly the missing wood was bought and then spent";
	EXPECT_LT(have(GameResID::ORE), 400);
}

TEST_F(HorizonsMarketTrade, withoutAMarketplaceNothingIsTraded)
{
	ASSERT_NO_FATAL_FAILURE(start(false));
	GameHandlerTestServer host(gameState(), owner);
	CGameHandler handler(host, gameState());
	handler.turnOrder->addPlayer(owner);
	handler.turnOrder->addPlayer(opponent);
	handler.turnOrder->onGameStarted();
	MarketAuthority authority(handler);
	developFor(authority);
	EXPECT_TRUE(authority.trades.empty());
	EXPECT_EQ(have(GameResID::WOOD), 0);
}

TEST_F(HorizonsMarketTrade, aRefusedTradeIsNotSentAgainInTheSameTurn)
{
	ASSERT_NO_FATAL_FAILURE(start(true));
	GameHandlerTestServer host(gameState(), owner);
	CGameHandler handler(host, gameState());
	handler.turnOrder->addPlayer(owner);
	handler.turnOrder->addPlayer(opponent);
	handler.turnOrder->onGameStarted();
	MarketAuthority authority(handler);
	authority.refuseTrades = true;
	developFor(authority);
	EXPECT_EQ(authority.trades.size(), 1u) << "the unchanged request must not be repeated";
	EXPECT_EQ(have(GameResID::WOOD), 0);
}
