/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/CaravanPacks.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../server/CGameHandler.h"

namespace caravanTest
{
inline const PlayerColor owner(0);
inline const PlayerColor enemy(1);
inline const CreatureID archer(2);
inline const CreatureID pikeman(0);
inline const int3 passage(18, 11, 0);

class CaravanTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
	bool stackExperience = false;
	void mapLoaded(CMap * map) override
	{
		TinyMapGameTest::mapLoaded(map);
		if(stackExperience)
		{
			JsonNode enabled;
			enabled.Bool() = true;
			map->overrideGameSetting(EGameSettings::MODULE_STACK_EXPERIENCE, enabled);
		}
	}

	CGTownInstance * origin = nullptr;
	CGTownInstance * target = nullptr;
	CGTownInstance * thirdTown = nullptr;
	CGDwelling * firstDwelling = nullptr;
	CGDwelling * secondDwelling = nullptr;
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;

	void prepare()
	{
		const int3 originPosition(6, 10, 0);
		const int3 targetPosition(31, 11, 0);
		const int3 thirdPosition(9, 26, 0);
		const int3 firstDwellingPosition(8, 15, 0);
		const int3 secondDwellingPosition(11, 19, 0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(owner).playerActive(enemy)
			.town(originPosition, FactionID::CASTLE, owner).townGarrison({{archer, 11}})
			.town(targetPosition, FactionID::CASTLE, owner).townGarrison({})
			.town(thirdPosition, FactionID::CASTLE, owner).townGarrison({})
			.dwelling(firstDwellingPosition, MapObjectSubID(56), owner)
			.dwelling(secondDwellingPosition, MapObjectSubID(56), owner)
			.hero({27, 25, 0}, HeroTypeID(1), enemy).heroGarrison({{pikeman, 7}})
			.hero({4, 25, 0}, HeroTypeID(0), owner);
		startWithMap(std::move(builder));
		origin = expectAt<CGTownInstance>(originPosition);
		target = expectAt<CGTownInstance>(targetPosition);
		thirdTown = expectAt<CGTownInstance>(thirdPosition);
		firstDwelling = expectAt<CGDwelling>(firstDwellingPosition);
		secondDwelling = expectAt<CGDwelling>(secondDwellingPosition);
		ASSERT_NE(origin, nullptr);
		ASSERT_NE(target, nullptr);
		ASSERT_NE(thirdTown, nullptr);
		ASSERT_NE(firstDwelling, nullptr);
		ASSERT_NE(secondDwelling, nullptr);
		firstDwelling->creatures = {{8, {archer}}};
		secondDwelling->creatures = {{9, {archer, pikeman}}};
		firstDwelling->clearSlots();
		secondDwelling->clearSlots();
		revealMap(owner);
		server = std::make_unique<GameHandlerTestServer>(gameState(), owner);
		handler = std::make_unique<CGameHandler>(*server, gameState());
	}

	int troopCount(const CGTownInstance & town, CreatureID creature) const
	{
		int total = 0;
		for(const auto & [slot, stack] : town.Slots())
			if(stack->getCreatureID() == creature)
				total += stack->getCount();
		return total;
	}

	CaravanCommand transfer(int amount = 4) const
	{
		CaravanCommand order;
		order.action = caravans::Action::Transfer;
		order.player = owner;
		order.origin = origin->id;
		order.destination = target->id;
		order.expectedNextId = gameState()->nextCaravanId;
		order.transfers = {{SlotID(0), archer, amount}};
		return order;
	}

	void advanceUntilDelivered()
	{
		for(int turn = 0; turn < 20 && !gameState()->caravans.empty(); ++turn)
			handler->advanceCaravans(owner);
		EXPECT_TRUE(gameState()->caravans.empty());
	}

	void narrowPassage(bool openAlternate)
	{
		for(int y = 0; y < map()->height; ++y)
			map()->getTile({passage.x, y, 0}).terrainType = ETerrainId::WATER;
		map()->getTile(passage).terrainType = ETerrainId::GRASS;
		if(openAlternate)
			map()->getTile({passage.x, 26, 0}).terrainType = ETerrainId::GRASS;
	}

	/// Everybody knows only what their team has seen, from now on.
	void startFogOfWar()
	{
		gameState()->sightWatch.start(*gameState(), SightWatch::Stage::CONCEAL);
		gameState()->rememberedObjects.start(*gameState());
	}

	void moveEnemy(int3 position)
	{
		const auto * hero = findHeroByOwner(enemy);
		ASSERT_NE(hero, nullptr);
		ChangeObjPos relocate;
		relocate.objid = hero->id;
		relocate.nPos = position;
		relocate.initiator = enemy;
		gameState()->apply(relocate);
		ASSERT_EQ(hero->visitablePos(), position);
	}

	void changeOwner(const CGObjectInstance & object, PlayerColor newOwner)
	{
		handler->setObjPropertyID(object.id, ObjProperty::OWNER, newOwner);
	}

	const caravans::Caravan & pending() const
	{
		return gameState()->caravans.begin()->second;
	}
};
}
