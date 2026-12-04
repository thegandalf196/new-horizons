/*
 * HeroRecruitmentTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "GameStateTest.h"

#include "../../lib/gameState/TavernHeroesPool.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/CPlayerState.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../server/processors/HeroPoolProcessor.h"

/**
 * Test fixture for hero recruitment netpack tests.
 * Inherits game setup and state management from GameStateTest.
 */
class HeroRecruitmentTest : public GameStateTest
{
};

TEST_F(HeroRecruitmentTest, NewDayResetsAdventureSpellOpportunityForPooledHeroes)
{
	startTestGame();

	const auto heroesInPool = map->getHeroesInPool();
	ASSERT_FALSE(heroesInPool.empty());
	auto * pooledHero = map->tryGetFromHeroPool(heroesInPool.front());
	ASSERT_NE(pooledHero, nullptr);
	pooledHero->setNewHorizonsAdventureSpellCastToday(true);
	ASSERT_TRUE(pooledHero->hasNewHorizonsAdventureSpellCastToday());

	gameState->heroesPool->onNewDay();
	EXPECT_FALSE(pooledHero->hasNewHorizonsAdventureSpellCastToday());
}

// Test that hero recruitment properly assigns an ID to the recruited hero
TEST_F(HeroRecruitmentTest, DISABLED_recruitedHeroGetsId)
{
	startTestGame();

	// Get the first player and find a town
	PlayerColor playerColor = PlayerColor(0);
	auto * playerState = gameState->getPlayerState(playerColor);
	ASSERT_NE(playerState, nullptr);

	// Get initial state
	auto initialHeroes = playerState->getHeroes();
	size_t initialHeroCount = initialHeroes.size();

	// Find a town for recruitment
	auto towns = playerState->getTowns();
	ASSERT_FALSE(towns.empty()) << "Player must have at least one town for hero recruitment";
	auto * town = towns.front();
	ASSERT_NE(town, nullptr);

	// Get a hero type from the pool
	auto poolHeroes = gameState->heroesPool->getHeroesFor(playerColor);
	ASSERT_FALSE(poolHeroes.empty()) << "Hero pool must have heroes available";

	const auto * poolHero = poolHeroes.front();
	ASSERT_NE(poolHero, nullptr);
	HeroTypeID heroType = poolHero->getHeroTypeID();

	// Create and apply HeroRecruited pack
	HeroRecruited pack;
	pack.tid = town->id;
	pack.hid = heroType;
	pack.player = playerColor;
	pack.tile = town->visitablePos();

	gameEventCallback->sendAndApply(pack);

	// Verify player now has one more hero
	auto finalHeroes = playerState->getHeroes();
	EXPECT_EQ(finalHeroes.size(), initialHeroCount + 1)
		<< "Player should have exactly one more hero after recruitment";

	// Find the newly recruited hero
	CGHeroInstance * recruitedHero = nullptr;
	for (auto * hero : finalHeroes)
	{
		if (std::find(initialHeroes.begin(), initialHeroes.end(), hero) == initialHeroes.end())
		{
			recruitedHero = hero;
			break;
		}
	}

	ASSERT_NE(recruitedHero, nullptr) << "Recruited hero must exist in player's hero list";

	// This is the key assertion that validates our fix:
	// The hero must have an ID assigned after being added to the map
	EXPECT_TRUE(recruitedHero->id.hasValue())
		<< "Recruited hero must have an ID assigned (validates fix for assertion crash)";

	// Verify other properties
	EXPECT_EQ(recruitedHero->getOwner(), playerColor)
		<< "Recruited hero must be owned by the recruiting player";
	EXPECT_EQ(recruitedHero->visitablePos(), town->visitablePos())
		<< "Recruited hero must be at town's position";
	EXPECT_EQ(recruitedHero->getHeroTypeID(), heroType)
		<< "Recruited hero must have the correct hero type";

	// Verify the hero is on the map
	auto * heroOnMap = dynamic_cast<CGHeroInstance *>(map->getObject(recruitedHero->id));
	EXPECT_EQ(heroOnMap, recruitedHero)
		<< "Recruited hero must be retrievable from map by ID";
}

// Test hero recruitment without a town (should still assign ID)
TEST_F(HeroRecruitmentTest, DISABLED_recruitedHeroWithoutTownGetsId)
{
	startTestGame();

	PlayerColor playerColor = PlayerColor(0);
	auto * playerState = gameState->getPlayerState(playerColor);
	ASSERT_NE(playerState, nullptr);

	auto poolHeroes = gameState->heroesPool->getHeroesFor(playerColor);
	ASSERT_FALSE(poolHeroes.empty());

	const auto * poolHero = poolHeroes.front();
	HeroTypeID heroType = poolHero->getHeroTypeID();

	// Recruit hero without a town (tavern can be in random locations)
	HeroRecruited pack;
	pack.tid = ObjectInstanceID(); // No town
	pack.hid = heroType;
	pack.player = playerColor;
	pack.tile = int3(5, 5, 0); // Random valid position

	gameEventCallback->sendAndApply(pack);

	// Find the recruited hero
	auto finalHeroes = playerState->getHeroes();
	ASSERT_FALSE(finalHeroes.empty());

	auto * recruitedHero = finalHeroes.back();
	ASSERT_NE(recruitedHero, nullptr);

	// Key assertion: ID must be assigned even without a town
	EXPECT_TRUE(recruitedHero->id.hasValue())
		<< "Hero recruited without town must still have ID assigned";

	EXPECT_EQ(recruitedHero->getOwner(), playerColor);
	EXPECT_EQ(recruitedHero->getHeroTypeID(), heroType);
}

TEST_F(HeroRecruitmentTest, recruitedHeroGetsFreshInstanceNameWhenPoolEntryConflicts)
{
	startTestGame();

	PlayerColor playerColor = PlayerColor::NEUTRAL;

	for (int playerIndex = 0; playerIndex < PlayerColor::PLAYER_LIMIT_I; ++playerIndex)
	{
		const auto currentPlayer = PlayerColor(playerIndex);
		if (gameState->getPlayerState(currentPlayer))
		{
			playerColor = currentPlayer;
			break;
		}
	}

	ASSERT_TRUE(playerColor.isValidPlayer()) << "Test map must provide a recruitable hero";
	auto * playerState = gameState->getPlayerState(playerColor);
	ASSERT_NE(playerState, nullptr);

	const auto heroesInPool = map->getHeroesInPool();
	ASSERT_FALSE(heroesInPool.empty()) << "Test map must provide a hero in the recruitment pool";
	auto * pooledHero = map->tryGetFromHeroPool(heroesInPool.front());
	ASSERT_NE(pooledHero, nullptr);

	auto objects = map->getObjects();
	ASSERT_FALSE(objects.empty()) << "Test map must contain at least one object";
	const std::string staleInstanceName = objects.front()->instanceName;
	pooledHero->instanceName = staleInstanceName;

	HeroRecruited pack;
	pack.tid = ObjectInstanceID();
	pack.hid = pooledHero->getHeroTypeID();
	pack.player = playerColor;
	pack.tile = int3(5, 5, 0);

	ASSERT_NO_THROW(gameEventCallback->sendAndApply(pack));

	auto * recruitedHero = dynamic_cast<CGHeroInstance *>(map->getObject(pooledHero->id));
	ASSERT_NE(recruitedHero, nullptr);
	EXPECT_NE(recruitedHero->instanceName, staleInstanceName);
	EXPECT_EQ(map->instanceNames.count(recruitedHero->instanceName), 1);
}

namespace
{
const PlayerColor firstHireOwner(0);
const PlayerColor firstHireOpponent(1);

class FirstTavernHireTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }

	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(firstHireOwner).playerActive(firstHireOpponent)
			.town({8, 10, 0}, FactionID::CASTLE, firstHireOwner).townGarrison({})
			.town({28, 30, 0}, FactionID::CASTLE, firstHireOpponent).townGarrison({})
			.hero({18, 18, 0}, HeroTypeID(0), firstHireOwner).heroGarrison({{CreatureID(0), 1}})
			.hero({28, 24, 0}, HeroTypeID(1), firstHireOpponent).heroGarrison({{CreatureID(0), 1}})
			.hero({24, 5, 0}, HeroTypeID(2), PlayerColor::NEUTRAL).heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(builder));
		for(auto player : {firstHireOwner, firstHireOpponent})
		{
			auto towns = gameState()->getPlayerState(player)->getTowns();
			ASSERT_EQ(towns.size(), 1u);
			towns.front()->addBuilding(BuildingID::TAVERN);
			towns.front()->setVisitingHero(nullptr);
		}
		server = std::make_unique<GameHandlerTestServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		for(auto player : {firstHireOwner, firstHireOpponent})
		{
			handler->heroPool->onNewWeek(player);
			ASSERT_FALSE(gameState()->heroesPool->getHeroesFor(player).empty());
		}
	}

	void TearDown() override
	{
		handler.reset();
		server.reset();
		TinyMapGameTest::TearDown();
	}

	CGTownInstance * hiringTown(PlayerColor player) const
	{
		return gameState()->getPlayerState(player)->getTowns().front();
	}

	HeroTypeID offeredHero(PlayerColor player) const
	{
		return gameState()->heroesPool->getHeroesFor(player).front()->getHeroTypeID();
	}

	void setGold(PlayerColor player, int amount)
	{
		SetResources resources;
		resources.player = player;
		resources.mode = ChangeValueMode::ABSOLUTE;
		resources.res = gameState()->getPlayerState(player)->resources;
		resources.res[EGameResID::GOLD] = amount;
		handler->sendAndApply(resources);
	}

	bool hire(PlayerColor player)
	{
		return handler->heroPool->hireHero(hiringTown(player)->id, offeredHero(player), player, HeroTypeID::NONE);
	}

	std::shared_ptr<CGameState> reload() const
	{
		auto restored = std::make_shared<CGameState>();
		restored->preInit(LIBRARY);
		restored->loadFromMemory(gameState()->saveToMemory());
		return restored;
	}

	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;
};
}

TEST_F(FirstTavernHireTest, FirstHirePaysExactlyOneThousandAndNextHirePaysTheOrdinaryPrice)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_FALSE(gameState()->getPlayerState(firstHireOwner)->getHeroes().empty());
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 1000);
	setGold(firstHireOwner, 1000);
	ASSERT_TRUE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 0);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 2500);

	// The successful hire consumed the match allowance even if every hero is later lost.
	const auto heroes = gameState()->getPlayerState(firstHireOwner)->getHeroes();
	for(const auto * hero : heroes)
		ASSERT_TRUE(handler->removeObject(hero, firstHireOwner));
	ASSERT_TRUE(gameState()->getPlayerState(firstHireOwner)->getHeroes().empty());
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 2500);
	setGold(firstHireOwner, 2499);
	EXPECT_FALSE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 2499);
	setGold(firstHireOwner, 2500);
	ASSERT_TRUE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 0);
}

TEST_F(FirstTavernHireTest, RejectedRequestsPreserveGoldOfferAndFirstHireAllowance)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto offered = offeredHero(firstHireOwner);
	const auto initialCount = gameState()->getPlayerState(firstHireOwner)->getHeroes().size();
	setGold(firstHireOwner, 999);
	EXPECT_FALSE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 999);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 1000);
	EXPECT_EQ(offeredHero(firstHireOwner), offered);

	setGold(firstHireOwner, 1000);
	auto * resident = gameState()->getPlayerState(firstHireOwner)->getHeroes().front();
	hiringTown(firstHireOwner)->setVisitingHero(resident);
	EXPECT_FALSE(hire(firstHireOwner));
	hiringTown(firstHireOwner)->setVisitingHero(nullptr);
	EXPECT_FALSE(handler->heroPool->hireHero(hiringTown(firstHireOwner)->id, HeroTypeID::NONE,
		firstHireOwner, HeroTypeID::NONE));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 1000);
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->getHeroes().size(), initialCount);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 1000);
	EXPECT_EQ(offeredHero(firstHireOwner), offered);
	ASSERT_TRUE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 0);
}

TEST_F(FirstTavernHireTest, PlayersKeepIndependentFirstHireAllowances)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	setGold(firstHireOwner, 1000);
	setGold(firstHireOpponent, 1000);
	ASSERT_TRUE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 2500);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOpponent), 1000);
	ASSERT_TRUE(hire(firstHireOpponent));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOpponent)->resources[EGameResID::GOLD], 0);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOpponent), 2500);
}

TEST_F(FirstTavernHireTest, StartingAndFreelyTransferredHeroesKeepFirstPaidHireAvailable)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->getHeroes().size(), 1u);
	const auto * gift = findHeroAt({24, 5, 0});
	ASSERT_NE(gift, nullptr);
	handler->giveHero(gift->id, firstHireOwner);
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->getHeroes().size(), 2u);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 1000);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOpponent), 1000);
	setGold(firstHireOwner, 1000);
	ASSERT_TRUE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 0);
}

TEST_F(FirstTavernHireTest, SaveLoadPreservesAvailableAndConsumedDiscountsThroughRealHiring)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	setGold(firstHireOwner, 3500);
	{
		auto restored = reload();
		EXPECT_EQ(restored->getHeroRecruitmentGoldCost(firstHireOwner), 1000);
		GameHandlerTestServer restoredServer(restored);
		CGameHandler restoredHandler(restoredServer, restored);
		const auto * town = restored->getPlayerState(firstHireOwner)->getTowns().front();
		const auto hero = restored->heroesPool->getHeroesFor(firstHireOwner).front()->getHeroTypeID();
		ASSERT_TRUE(restoredHandler.heroPool->hireHero(town->id, hero, firstHireOwner, HeroTypeID::NONE));
		EXPECT_EQ(restored->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 2500);
		EXPECT_EQ(restored->getHeroRecruitmentGoldCost(firstHireOwner), 2500);
	}
	ASSERT_TRUE(hire(firstHireOwner));
	ASSERT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 2500);
	auto restored = reload();
	EXPECT_EQ(restored->getHeroRecruitmentGoldCost(firstHireOwner), 2500);
	EXPECT_EQ(restored->getHeroRecruitmentGoldCost(firstHireOpponent), 1000);
	GameHandlerTestServer restoredServer(restored);
	CGameHandler restoredHandler(restoredServer, restored);
	auto * town = restored->getPlayerState(firstHireOwner)->getTowns().front();
	town->setVisitingHero(nullptr);
	const auto hero = restored->heroesPool->getHeroesFor(firstHireOwner).front()->getHeroTypeID();
	ASSERT_TRUE(restoredHandler.heroPool->hireHero(town->id, hero, firstHireOwner, HeroTypeID::NONE));
	EXPECT_EQ(restored->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 0);
}

TEST_F(FirstTavernHireTest, HistoricalPlayerLoadKeepsTheOrdinaryPriceAndRejectsDiscardingAnUnusedDiscount)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	PlayerState historical(gameState().get());
	historical.color = firstHireOwner;
	historical.firstTavernHireAvailable = false;
	CMemorySerializer legacy;
	legacy.oser.version = legacy.iser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS;
	ASSERT_NO_THROW(legacy.oser & historical);
	PlayerState restored(gameState().get());
	restored.firstTavernHireAvailable = true;
	ASSERT_NO_THROW(legacy.iser & restored);
	EXPECT_FALSE(restored.firstTavernHireAvailable);

	CMemorySerializer unsupported;
	unsupported.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS;
	const auto * fresh = gameState()->getPlayerState(firstHireOwner);
	ASSERT_TRUE(fresh->firstTavernHireAvailable);
	EXPECT_THROW(unsupported.oser & *fresh, std::runtime_error);
	EXPECT_TRUE(unsupported.extractBuffer().empty());
	gameState()->getPlayerState(firstHireOwner)->firstTavernHireAvailable = restored.firstTavernHireAvailable;
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(firstHireOwner), 2500);
	setGold(firstHireOwner, 1000);
	EXPECT_FALSE(hire(firstHireOwner));
	setGold(firstHireOwner, 2500);
	ASSERT_TRUE(hire(firstHireOwner));
	EXPECT_EQ(gameState()->getPlayerState(firstHireOwner)->resources[EGameResID::GOLD], 0);
}
