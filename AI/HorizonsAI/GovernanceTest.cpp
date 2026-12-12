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
