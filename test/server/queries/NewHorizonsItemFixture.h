/* Part of VCMI / New Horizons tests. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../mock/GameHandlerTestServer.h"
#include "../../mock/TinyH3MBuilder.h"
#include "../../mock/TinyMapGameTest.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/entities/artifact/ArtifactUtils.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/gameState/TavernSlot.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../lib/pathfinder/TurnInfo.h"
#include "../../../server/CGameHandler.h"

/// Two heroes of one player, both without items, and a hero of another player.
class NewHorizonsItemFixture : public TinyMapGameTest
{
protected:
	inline static const PlayerColor PLAYER{0};
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;
	CGHeroInstance * hero = nullptr;
	CGHeroInstance * other = nullptr;
	/// Daily Movement without any item.
	int own = 0;

	virtual std::unique_ptr<GameHandlerTestServer> makeServer()
	{
		return std::make_unique<GameHandlerTestServer>(gameState(), PLAYER);
	}

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).name("HeroItems")
			.playerActive(PLAYER)
			.playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(0), PLAYER)
			.hero({6, 5, 0}, HeroTypeID(1), PLAYER)
			.hero({20, 20, 0}, HeroTypeID(2), PlayerColor(1));
		startWithMap(std::move(builder));
		server = makeServer();
		handler = std::make_unique<CGameHandler>(*server, gameState());
		hero = findHeroAt({5, 5, 0});
		other = findHeroAt({6, 5, 0});
		ASSERT_TRUE(hero && other);
		ASSERT_TRUE(hero->usesNewHorizonsMovement());
		// A random starting bonus may be an artifact, in a slot that a test needs.
		for(const auto * bare : {hero, other})
			undress(*bare);
		own = hero->movementPointsLimit();
		ASSERT_GT(own, 100);
	}

	void undress(const CGHeroInstance & target)
	{
		BulkEraseArtifacts erase;
		erase.artHolder = target.id;
		for(const auto & [slot, info] : target.artifactsWorn)
			if(!info.locked && slot != ArtifactPosition::SPELLBOOK && slot != ArtifactPosition::MACH4)
				erase.posPack.push_back(slot);
		if(!erase.posPack.empty())
			handler->sendAndApply(erase);
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	static ArtifactID artifact(const char * key)
	{
		return ArtifactID(ArtifactID::decode(key));
	}

	void give(CGHeroInstance * target, const char * key, ArtifactPosition slot)
	{
		ASSERT_TRUE(handler->giveHeroNewArtifact(target, artifact(key), slot));
	}

	void move(const CGHeroInstance * from, ArtifactPosition source, const CGHeroInstance * to, ArtifactPosition destination)
	{
		BulkMoveArtifacts pack(PLAYER, from->id, to->id, false);
		if(to->getArt(destination) && ArtifactUtils::isSlotEquipment(destination))
			pack.artsPack1.emplace_back(destination, source);
		pack.artsPack0.emplace_back(source, destination);
		handler->sendAndApply(pack);
	}

	void takeOff(ArtifactPosition slot)
	{
		move(hero, slot, hero, ArtifactPosition::BACKPACK_START);
	}

	void spend(int points)
	{
		handler->setMovePoints(hero->id, hero->movementPointsRemaining() - points);
	}

	static int share(int amount, int kept, int limit)
	{
		return amount * std::min(kept, limit) / limit;
	}

	/// A boat beside the hero, who boards it with the Movement that boarding leaves.
	void board(bool free = true)
	{
		const int3 harbour(5, 6, 0);
		if(free)
			hero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::FREE_SHIP_BOARDING,
				BonusSource::OTHER, 1, BonusSourceID()));
		map()->getTile(harbour).terrainType = ETerrainId::WATER;
		handler->createBoat(harbour, BoatId::CASTLE, PLAYER);
		cross(TryMoveHero::EMBARK, harbour);
		ASSERT_TRUE(hero->inBoat());
	}

	void land()
	{
		cross(TryMoveHero::DISEMBARK, {5, 5, 0});
		ASSERT_FALSE(hero->inBoat());
	}

	/// The step itself costs nothing here, so that the numbers show only the change of the limit.
	void cross(TryMoveHero::EResult result, const int3 & destination)
	{
		TryMoveHero pack;
		pack.id = hero->id;
		pack.result = result;
		pack.start = hero->anchorPos();
		pack.end = hero->convertFromVisitablePos(destination);
		const auto info = hero->getTurnInfo(0);
		pack.movePoints = hero->movementPointsAfterEmbark(hero->movementPointsRemaining(), 0,
			result == TryMoveHero::DISEMBARK, info.get());
		handler->sendAndApply(pack);
	}

	/// Dismisses the hero and hires them again on the same day.
	void rehire(const int3 & position)
	{
		const auto type = hero->getHeroTypeID();
		ASSERT_TRUE(handler->removeObject(hero, PLAYER));
		SetAvailableHero offer;
		offer.player = PLAYER;
		offer.slotID = TavernHeroSlot::NATIVE;
		offer.roleID = TavernSlotRole::SINGLE_UNIT;
		offer.hid = type;
		offer.army.setCreature(SlotID(0), CreatureID(0), 1);
		offer.replenishPoints = true;
		handler->sendAndApply(offer);
		HeroRecruited recruit;
		recruit.hid = type;
		recruit.player = PLAYER;
		recruit.tile = position;
		handler->sendAndApply(recruit);
		hero = findHeroAt(position);
		ASSERT_NE(hero, nullptr);
	}
};
