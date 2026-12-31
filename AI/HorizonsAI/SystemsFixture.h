/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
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

/// A small game in which the commands of a computer player are carried out at once.
namespace horizonsSystems
{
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

class Fixture : public TinyMapGameTest
{
protected:
	static inline const PlayerColor owner{0};
	static inline const PlayerColor opponent{1};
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
