/*
 * NewHorizonsLeadershipAdmissionTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later
 */
#include "StdInc.h"
#include "ArmyAdmissionTestFixture.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <limits>
#include <string>
#include <tuple>
#include <vector>

#include "../../lib/GameConstants.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/gameState/UpgradeInfo.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../server/CGameHandler.h"
#include "../../server/IGameServer.h"
#include "../../server/queries/QueriesProcessor.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyH3MBuilder.h"
#include "../mock/TinyMapGameTest.h"

namespace newHorizonsLeadershipAdmissionTest
{


using armyAdmissionTest::LeadershipRecordingServer;
using armyAdmissionTest::NewHorizonsLeadershipAdmissionTest;
using armyAdmissionTest::NewHorizonsCampaignUpgradeLeadershipTest;
using armyAdmissionTest::LegacyLeadershipAdmissionTest;
using armyAdmissionTest::NewHorizonsLeadershipSaveTransferTest;

TEST_P(NewHorizonsCampaignUpgradeLeadershipTest, SpecialUpgradeAllowsOversizedStacksAndChargesTheFullPrice)
{
	const bool dracon = GetParam() == 0;
	const PlayerColor player(0);
	const HeroTypeID identity = heroType(dracon ? "core:dracon" : "core:gelu");
	const CreatureID source(CreatureID::decode(dracon ? "core:mage" : "core:woodElf"));
	const CreatureID target(CreatureID::decode(dracon ? "core:enchanter" : "core:sharpshooter"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).playerActive(player).hero({5, 5, 0}, identity, player).heroExperience(0)
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));
	auto * hero = gameState()->getMap().getHero(identity);
	ASSERT_NE(hero, nullptr);
	const auto targetCapacity = coordination(*hero, target);
	const auto sourceCapacity = coordination(*hero, source);
	ASSERT_TRUE(targetCapacity);
	ASSERT_TRUE(sourceCapacity);
	ASSERT_GT(targetCapacity->capacity, 0);
	ASSERT_LE(targetCapacity->capacity + 1, sourceCapacity->capacity);
	EXPECT_EQ(targetCapacity->requirement, dracon ? 380 : 170);
	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), source, targetCapacity->capacity + 1));
	UpgradeInfo upgrade(source);
	gameState()->fillUpgradeInfo(hero, SlotID(0), upgrade);
	ASSERT_TRUE(vstd::contains(upgrade.getAvailableUpgrades(), target));
	const auto perCreatureCost = upgrade.getUpgradeCostsFor(target);
	auto * playerState = gameState()->getPlayerState(player);
	for(size_t resource = 0; resource < GameConstants::RESOURCE_QUANTITY; ++resource)
		playerState->resources[resource] = 100000;
	gameState()->actingPlayers.insert(player);
	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	const auto resourcesBefore = playerState->resources;
	const auto capabilityBefore = hero->getCapabilityRules();
	UpgradeCreature excessive(SlotID(0), hero->id, target);
	excessive.player = player;
	excessive.requestID = 740;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, excessive);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(hero->getCreature(SlotID(0))->getId(), target);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), targetCapacity->capacity + 1);
	EXPECT_EQ(hero->stacksCount(), 1);
	EXPECT_EQ(playerState->resources, resourcesBefore - perCreatureCost * (targetCapacity->capacity + 1));
	EXPECT_EQ(hero->getCapabilityRules(), capabilityBefore);
	EXPECT_EQ(server.stackTypePacks, 1);
	EXPECT_EQ(server.resourcePacks, perCreatureCost.empty() ? 0 : 1);
	EXPECT_FALSE(server.hasLeadershipLimitMessage());
	expectOversizedEfficiency(*hero, SlotID(0));

	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), source, targetCapacity->capacity));
	const auto resourcesBeforeSecond = playerState->resources;
	UpgradeCreature exact(SlotID(0), hero->id, target);
	exact.player = player;
	exact.requestID = 741;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, exact);
	ASSERT_EQ(server.responses.size(), 2u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(hero->getCreature(SlotID(0))->getId(), target);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), targetCapacity->capacity);
	EXPECT_EQ(hero->stacksCount(), 1);
	EXPECT_EQ(playerState->resources, resourcesBeforeSecond - perCreatureCost * targetCapacity->capacity);
	EXPECT_EQ(hero->getCapabilityRules(), capabilityBefore);
	EXPECT_EQ(server.stackTypePacks, 2);
	EXPECT_EQ(server.resourcePacks, perCreatureCost.empty() ? 0 : 2);
}

INSTANTIATE_TEST_SUITE_P(DraconAndGelu, NewHorizonsCampaignUpgradeLeadershipTest, ::testing::Values(0, 1));

TEST_F(NewHorizonsLeadershipAdmissionTest, StrongholdBlacksmithUsesSavedOffersAndBallistaYardTrainsSiegeOncePerHero)
{
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town({12, 12, 0}, FactionID::STRONGHOLD, player)
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.heroGarrison({{CreatureID(0), 1}});
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(town, nullptr);
	town->addBuilding(BuildingID::BLACKSMITH);
	town->addBuilding(BuildingID::SPECIAL_3);

	// The Blacksmith stocks the universal Ballista and the local Cart and Tent variants.
	const ArtifactID musterDrum(ArtifactID::decode("new-horizons:musterDrum"));
	const ArtifactID shamansYurt(ArtifactID::decode("new-horizons:shamansYurt"));
	const auto offers = town->getWarMachineShopOffers();
	ASSERT_EQ(offers.size(), 3u);
	EXPECT_EQ(offers[0].artifact, ArtifactID::BALLISTA);
	EXPECT_EQ(offers[1].artifact, musterDrum);
	EXPECT_EQ(offers[2].artifact, shamansYurt);
	EXPECT_FALSE(std::any_of(offers.begin(), offers.end(),
		[](const auto & offer) { return offer.artifact == ArtifactID::CATAPULT
			|| offer.artifact == ArtifactID::AMMO_CART || offer.artifact == ArtifactID::FIRST_AID_TENT; }));

	// Stronghold favours the Cart: its local variant costs 75% of 3,000 Gold.
	EXPECT_EQ(musterDrum.toArtifact()->getPrice(), 3000);
	const int cartPrice = 2250;
	EXPECT_EQ(offers[1].price, cartPrice);

	town->setVisitingHero(hero);
	grantResources(player, GameResID(EGameResID::GOLD), 10000);
	const auto goldAvailable = gameState()->getPlayerState(player)->resources[EGameResID::GOLD];
	GameHandlerTestServer server(gameState(), player);
	CGameHandler gameHandler(server, gameState());
	EXPECT_FALSE(gameHandler.buyArtifact(hero->id, ArtifactID::CATAPULT));
	EXPECT_FALSE(gameHandler.buyArtifact(hero->id, ArtifactID::AMMO_CART));
	EXPECT_EQ(gameState()->getPlayerState(player)->resources[EGameResID::GOLD], goldAvailable);
	ASSERT_TRUE(gameHandler.buyArtifact(hero->id, musterDrum));
	EXPECT_TRUE(hero->hasArt(musterDrum));
	EXPECT_EQ(gameState()->getPlayerState(player)->resources[EGameResID::GOLD], goldAvailable - cartPrice);

	auto countSiegeBonuses = [hero]()
	{
		return std::count_if(hero->getExportedBonusList().begin(), hero->getExportedBonusList().end(),
			[](const auto & bonus) { return bonus->type == BonusType::SIEGE_RATING; });
	};
	// Christian's authored starting War Machines is Basic (+20 Siege).
	// Purchasing a machine did not train the hero; the Yard's visit permanently
	// adds 20 to that independent skill rating, once per hero per Yard.
	ASSERT_TRUE(hero->getSiegeCapabilities());
	ASSERT_EQ(hero->getSiegeCapabilities()->warMachinesRank, 1);
	const auto siegeBeforeVisit = hero->getSiegeCapabilities()->siegeRating;
	ASSERT_EQ(siegeBeforeVisit, 20);
	ASSERT_EQ(countSiegeBonuses(), 0);
	ASSERT_TRUE(town->rewardableBuildings.contains(BuildingID::SPECIAL_3));
	hero->pos = town->visitablePos() - hero->getVisitableOffset();
	town->onHeroVisit(gameHandler, hero);
	ASSERT_EQ(countSiegeBonuses(), 1);
	ASSERT_TRUE(hero->getSiegeCapabilities());
	EXPECT_EQ(hero->getSiegeCapabilities()->siegeRating, siegeBeforeVisit + 20);
	auto bonus = *std::find_if(hero->getExportedBonusList().begin(), hero->getExportedBonusList().end(),
		[](const auto & candidate) { return candidate->type == BonusType::SIEGE_RATING; });
	EXPECT_EQ(bonus->val, 20);
	EXPECT_EQ(bonus->duration, BonusDuration::PERMANENT);

	// A repeat visit, even in a later week, does not train the same hero again.
	for(int day = 0; day < 8; ++day)
		gameHandler.onNewTurn();
	town->onHeroVisit(gameHandler, hero);
	EXPECT_EQ(countSiegeBonuses(), 1);
	EXPECT_EQ(hero->getSiegeCapabilities()->siegeRating, siegeBeforeVisit + 20);
}

namespace
{
TinyH3M::TinyH3MBuilder fullArmyDuplicateJoinMap()
{
    const CreatureID pikeman(CreatureID::decode("core:pikeman"));
    const CreatureID archer(CreatureID::decode("core:archer"));
    const CreatureID swordsman(CreatureID::decode("core:swordsman"));
    const CreatureID griffin(CreatureID::decode("core:griffin"));
    const CreatureID monk(CreatureID::decode("core:monk"));
    const CreatureID cavalier(CreatureID::decode("core:cavalier"));
    const CreatureID angel(CreatureID::decode("core:angel"));
    const CreatureID centaur(CreatureID::decode("core:centaur"));

    TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
    builder.size(48, false).playerActive(PlayerColor(0))
        .town({12, 12, 0}, FactionID::CASTLE, PlayerColor(0))
        // Duplicate incoming types are legal in an armed source.  The archer
        // is deliberately absent from the full destination army, exercising
        // the manual garrison fallback as well.
        .townGarrison({{pikeman, 3}, {pikeman, 4}, {archer, 2}})
        .hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:christian")), PlayerColor(0))
        .heroGarrison({
            {pikeman, 1}, {swordsman, 1}, {griffin, 1}, {monk, 1},
            {cavalier, 1}, {angel, 1}, {centaur, 1}
        }).playerActive(PlayerColor(1))
        .town({35, 35, 0}, FactionID::CASTLE, PlayerColor(1));
    return builder;
}
}

TEST_F(NewHorizonsLeadershipAdmissionTest, FullArmyJoinKeepsUnmatchedTypesAndAllowsOversizedDuplicateMerges)
{
    const CreatureID pikeman(CreatureID::decode("core:pikeman"));
    const CreatureID archer(CreatureID::decode("core:archer"));
    startWithMap(fullArmyDuplicateJoinMap());

    auto * hero = findHeroByOwner(PlayerColor(0));
    auto * source = findFirst<CGTownInstance>();
    ASSERT_NE(hero, nullptr);
    ASSERT_NE(source, nullptr);

    const auto pikemanCapacity = coordination(*hero, pikeman);
    ASSERT_TRUE(pikemanCapacity);
    ASSERT_GT(pikemanCapacity->capacity, 1);
    hero->setStackCount(SlotID(0), pikemanCapacity->capacity - 1);
    ASSERT_EQ(hero->stacksCount(), GameConstants::ARMY_SIZE);
    ASSERT_EQ(source->stacksCount(), 3);

    LeadershipRecordingServer server(gameState());
    CGameHandler gameHandler(server, gameState());
    gameState()->actingPlayers.insert(PlayerColor(0));
    // Seven occupied slots cannot accept an unmatched eighth creature type.
    // Disable automatic merging so both real manual requests still have a source.
    gameHandler.tryJoiningArmy(source, hero, false, false);
    EXPECT_EQ(hero->getStackCount(SlotID(0)), pikemanCapacity->capacity - 1);
    EXPECT_EQ(source->stacksCount(), 3);
    ASSERT_EQ(server.garrisonDialogs, 1);
    for(int slot = 0; slot < 2; ++slot)
    {
        ArrangeStacks merge(2, SlotID(slot), SlotID(0), source->id, hero->id, 0);
        merge.player = PlayerColor(0);
        merge.requestID = 400 + slot;
        gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, merge);
        ASSERT_EQ(server.responses.size(), static_cast<size_t>(slot + 1));
        ASSERT_TRUE(server.responses.back().result);
    }
    EXPECT_EQ(hero->getStackCount(SlotID(0)), pikemanCapacity->capacity + 6);
    EXPECT_EQ(source->stacksCount(), 1);
    ASSERT_NE(source->getCreature(SlotID(2)), nullptr);
    EXPECT_EQ(source->getCreature(SlotID(2))->getId(), archer);
    EXPECT_EQ(source->getStackCount(SlotID(2)), 2);
    EXPECT_EQ(hero->stacksCount(), GameConstants::ARMY_SIZE);
    expectOversizedEfficiency(*hero, SlotID(0));
}

TEST_F(NewHorizonsLeadershipAdmissionTest, FullArmyJoinAutomaticallyMergesMatchingStacksBeforeOpeningTheDialog)
{
    const CreatureID pikeman(CreatureID::decode("core:pikeman"));
    const CreatureID archer(CreatureID::decode("core:archer"));
    startWithMap(fullArmyDuplicateJoinMap());

    auto * hero = findHeroByOwner(PlayerColor(0));
    auto * source = findFirst<CGTownInstance>();
    ASSERT_NE(hero, nullptr);
    ASSERT_NE(source, nullptr);

    const auto pikemanCapacity = coordination(*hero, pikeman);
    ASSERT_TRUE(pikemanCapacity);
    ASSERT_GT(pikemanCapacity->capacity, 1);
    hero->setStackCount(SlotID(0), pikemanCapacity->capacity - 1);
    ASSERT_EQ(hero->stacksCount(), GameConstants::ARMY_SIZE);
    ASSERT_EQ(source->stacksCount(), 3);

    LeadershipRecordingServer server(gameState());
    CGameHandler gameHandler(server, gameState());
    gameState()->actingPlayers.insert(PlayerColor(0));
    // With merging enabled both matching stacks move before the archers need a dialog.
    gameHandler.tryJoiningArmy(source, hero, false, true);
    ASSERT_EQ(server.garrisonDialogs, 1);
    EXPECT_EQ(hero->getStackCount(SlotID(0)), pikemanCapacity->capacity + 6);
    EXPECT_EQ(source->stacksCount(), 1);
    ASSERT_NE(source->getCreature(SlotID(2)), nullptr);
    EXPECT_EQ(source->getCreature(SlotID(2))->getId(), archer);
    EXPECT_EQ(source->getStackCount(SlotID(2)), 2);
    EXPECT_EQ(hero->stacksCount(), GameConstants::ARMY_SIZE);
    expectOversizedEfficiency(*hero, SlotID(0));
}

TEST_F(NewHorizonsLeadershipAdmissionTest, FreeTierOneDwellingCollectsAllCreaturesAboveCoordinationThreshold)
{
    TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
    builder.size(36, false).playerActive(PlayerColor(0))
        // CREATURE_GENERATOR1 subtype 56 is the core Pikeman dwelling, a
        // guaranteed tier-one source for the free recruitment path.
        .dwelling({12, 12, 0}, MapObjectSubID(56), PlayerColor(0))
        .hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0));
    startWithMap(std::move(builder));

    auto * hero = findHeroByOwner(PlayerColor(0));
    auto * dwelling = findFirst<CGDwelling>();
    ASSERT_NE(hero, nullptr);
    ASSERT_NE(dwelling, nullptr);
    ASSERT_FALSE(dwelling->creatures.empty());
    ASSERT_FALSE(dwelling->creatures.front().second.empty());

    const CreatureID creature = dwelling->creatures.front().second.front();
    ASSERT_EQ(creature.toCreature()->getLevel(), 1);
    const auto capacity = coordination(*hero, creature);
    ASSERT_TRUE(capacity);

    hero->clearSlots();
    ASSERT_TRUE(hero->setCreature(SlotID(0), creature, capacity->capacity - 1));
    dwelling->creatures.front().first = 3;

    GameHandlerTestServer server(gameState(), PlayerColor(0));
    CGameHandler gameHandler(server, gameState());
    static_cast<const IObjectInterface *>(dwelling)->blockingDialogAnswered(gameHandler, hero, 1);

    EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 2);
    EXPECT_EQ(dwelling->creatures.front().first, 0u);
    expectOversizedEfficiency(*hero, SlotID(0));
}

TEST_F(NewHorizonsLeadershipAdmissionTest, AcceptedFollowersJoinAnOversizedStackAndRemoveTheObject)
{
	const CreatureID halfling(CreatureID::decode("core:halfling"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.monster({12, 12, 0}, halfling, 2, static_cast<int8_t>(CGCreature::Character::COMPLIANT))
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * wanderingFollowers = findFirst<CGCreature>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(wanderingFollowers, nullptr);
	const ObjectInstanceID wanderingFollowersId = wanderingFollowers->id;
	const auto capacity = coordination(*hero, halfling);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->capacity, 0);
	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), halfling, capacity->capacity));
	ASSERT_EQ(wanderingFollowers->getStackCount(SlotID(0)), 2);

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;
	gameHandler.objectVisited(wanderingFollowers, hero);
	ASSERT_NE(server.blockingDialogQuery, QueryID::NONE);
	ASSERT_TRUE(gameHandler.queryReply(server.blockingDialogQuery, 1, player));
	EXPECT_EQ(gameState()->getObjInstance(wanderingFollowersId), nullptr);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 2);
	expectOversizedEfficiency(*hero, SlotID(0));
	EXPECT_EQ(server.garrisonDialogs, 0);
	EXPECT_EQ(gameHandler.queries->topQuery(player), nullptr);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore);
	EXPECT_FALSE(server.hasLeadershipLimitMessage());
}

TEST_F(NewHorizonsLeadershipAdmissionTest, AcceptedFollowersUseAnEmptySlotWithoutAResidualGarrison)
{
	const CreatureID halfling(CreatureID::decode("core:halfling"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.monster({12, 12, 0}, halfling, 2, static_cast<int8_t>(CGCreature::Character::COMPLIANT))
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * wanderingFollowers = findFirst<CGCreature>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(wanderingFollowers, nullptr);
	const ObjectInstanceID wanderingFollowersId = wanderingFollowers->id;
	const auto capacity = coordination(*hero, halfling);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->capacity, 1);
	hero->clearSlots();
	ASSERT_EQ(hero->stacksCount(), 0);
	ASSERT_EQ(wanderingFollowers->getStackCount(SlotID(0)), 2);

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;
	gameHandler.objectVisited(wanderingFollowers, hero);
	ASSERT_NE(server.blockingDialogQuery, QueryID::NONE);
	ASSERT_TRUE(gameHandler.queryReply(server.blockingDialogQuery, 1, player));
	EXPECT_EQ(gameState()->getObjInstance(wanderingFollowersId), nullptr);
	EXPECT_EQ(hero->stacksCount(), 1);
	EXPECT_EQ(hero->getCreature(SlotID(0))->getId(), halfling);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 2);
	EXPECT_DOUBLE_EQ(newHorizonsHeroes::leadershipStackReadout(hero, halfling, 2).efficiency, 1.0);
	EXPECT_EQ(server.garrisonDialogs, 0);
	EXPECT_EQ(gameHandler.queries->topQuery(player), nullptr);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore);
	EXPECT_FALSE(server.hasLeadershipLimitMessage());
}

TEST_F(NewHorizonsLeadershipAdmissionTest, AcceptedFollowersCanBeSplitAfterImmediateJoinWithoutAStaleGarrison)
{
	const CreatureID halfling(CreatureID::decode("core:halfling"));
	const PlayerColor player(0);
	const PlayerColor opponent(1);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.playerActive(opponent)
		.hero({20, 20, 0}, heroType("core:valeska"), opponent)
		.monster({12, 12, 0}, halfling, 2, static_cast<int8_t>(CGCreature::Character::COMPLIANT));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * wanderingFollowers = findFirst<CGCreature>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(wanderingFollowers, nullptr);
	const ObjectInstanceID wanderingFollowersId = wanderingFollowers->id;
	const auto capacity = coordination(*hero, halfling);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->capacity, 1);
	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), halfling, capacity->capacity));
	ASSERT_EQ(wanderingFollowers->getStackCount(SlotID(0)), 2);

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;
	gameHandler.objectVisited(wanderingFollowers, hero);
	ASSERT_NE(server.blockingDialogQuery, QueryID::NONE);
	ASSERT_TRUE(gameHandler.queryReply(server.blockingDialogQuery, 1, player));
	EXPECT_EQ(gameState()->getObjInstance(wanderingFollowersId), nullptr);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 2);
	expectOversizedEfficiency(*hero, SlotID(0));
	EXPECT_EQ(server.garrisonDialogs, 0);
	EXPECT_EQ(gameHandler.queries->topQuery(player), nullptr);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore);
	EXPECT_FALSE(server.hasLeadershipLimitMessage());
	ASSERT_TRUE(gameState()->actingPlayers.contains(player));
	ArrangeStacks split(3, SlotID(0), SlotID(1), hero->id, hero->id, 2);
	split.player = player;
	split.requestID = 72;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, split);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	EXPECT_TRUE(server.playerEndsGamePacks.empty());
	EXPECT_TRUE(server.playerEndsTurnPacks.empty());
}

TEST_F(NewHorizonsLeadershipAdmissionTest, OrdinaryMergeCombinesAllAvailableCreaturesAboveCoordinationThreshold)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));

	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.heroGarrison({{pikeman, 17}, {pikeman, 2}})
		.playerActive(PlayerColor(1))
		.hero({25, 25, 0}, heroType("core:valeska"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto capacity = coordination(*hero, pikeman);
	ASSERT_TRUE(capacity);
	hero->setStackCount(SlotID(0), static_cast<TQuantity>(capacity->capacity));
	ASSERT_EQ(hero->getStackCount(SlotID(1)), 2);
	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));

	// Passing the full-efficiency threshold is legal and consumes the source.
	ArrangeStacks noFit(2, SlotID(1), SlotID(0), hero->id, hero->id, 0);
	noFit.player = PlayerColor(0);
	noFit.requestID = 41;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, noFit);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 2);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
	expectOversizedEfficiency(*hero, SlotID(0));

	// A second merge crosses the threshold without leaving an artificial remainder.
	hero->setStackCount(SlotID(0), capacity->capacity - 1);
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, 2));
	server.responses.clear();
	server.systemMessages = 0;
	ArrangeStacks partial(2, SlotID(1), SlotID(0), hero->id, hero->id, 0);
	partial.player = PlayerColor(0);
	partial.requestID = 42;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, partial);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 1);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
	ASSERT_TRUE(vstd::contains(gameState()->actingPlayers, PlayerColor(0)))
		<< "the next request must follow an active complete merge in the same game";
	const auto * playerState = gameState()->getPlayerState(PlayerColor(0));
	ASSERT_NE(playerState, nullptr);
	EXPECT_EQ(playerState->status, EPlayerStatus::INGAME);
	EXPECT_TRUE(server.playerEndsGamePacks.empty());
	EXPECT_TRUE(server.playerEndsTurnPacks.empty());
	ASSERT_EQ(gameHandler.queries->topQuery(PlayerColor(0)), nullptr);
	EXPECT_TRUE(server.targetedSystemMessageTexts.empty());

	// A count exactly at the full-efficiency threshold also consumes the source.
	hero->setStackCount(SlotID(0), capacity->capacity - 2);
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, 2));
	server.responses.clear();
	ArrangeStacks exactFit(2, SlotID(1), SlotID(0), hero->id, hero->id, 0);
	exactFit.player = PlayerColor(0);
	exactFit.requestID = 43;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, exactFit);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, RecruitmentUsesFirstMatchingStackBeyondCoordinationThreshold)
{
	ASSERT_TRUE(startRecruitmentAdmissionMap());
	const PlayerColor player(0);
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	const auto capacity = coordination(*hero, pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, capacity->capacity));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, 2));
	ASSERT_GT(town->getRecruitmentCost(pikeman)[EGameResID::GOLD], 0);
	const auto stockBefore = town->creatures.front().first;
	const auto unitCost = town->getRecruitmentCost(pikeman);
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;

	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	RecruitCreatures request(town->id, hero->id, pikeman, 3, 0);
	request.player = player;
	request.requestID = 501;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);

	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.responses.back().requestID, request.requestID);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 3);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	expectOversizedEfficiency(*hero, SlotID(0));
	EXPECT_EQ(town->creatures.front().first, stockBefore - 3);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore - unitCost * 3);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, RecruitmentMergesPastCoordinationThresholdBeforeUsingEmptySlot)
{
	ASSERT_TRUE(startRecruitmentAdmissionMap());
	const PlayerColor player(0);
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	const auto capacity = coordination(*hero, pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, capacity->capacity));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, capacity->capacity));
	ASSERT_EQ(hero->stacksCount(), 2);
	const auto stockBefore = town->creatures.front().first;
	const auto unitCost = town->getRecruitmentCost(pikeman);
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;

	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	RecruitCreatures request(town->id, hero->id, pikeman, 2, 0);
	request.player = player;
	request.requestID = 502;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);

	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 2);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), capacity->capacity);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(2)));
	expectOversizedEfficiency(*hero, SlotID(0));
	EXPECT_EQ(town->creatures.front().first, stockBefore - 2);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore - unitCost * 2);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, MatchingRecruitmentExceedsCoordinationButUnaffordableOrEmptyStockRejectsAtomically)
{
	ASSERT_TRUE(startRecruitmentAdmissionMap());
	const PlayerColor player(0);
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const std::array<CreatureID, 5> otherCreatures = {
		CreatureID(CreatureID::decode("core:archer")),
		CreatureID(CreatureID::decode("core:swordsman")),
		CreatureID(CreatureID::decode("core:griffin")),
		CreatureID(CreatureID::decode("core:monk")),
		CreatureID(CreatureID::decode("core:cavalier"))
	};
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	const auto capacity = coordination(*hero, pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, capacity->capacity));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, capacity->capacity));
	for(size_t index = 0; index < otherCreatures.size(); ++index)
		ASSERT_TRUE(hero->setCreature(SlotID(index + 2), otherCreatures[index], 1));
	ASSERT_EQ(hero->stacksCount(), GameConstants::ARMY_SIZE);
	const auto fullArmy = std::array<int32_t, GameConstants::ARMY_SIZE>{
		hero->getStackCount(SlotID(0)), hero->getStackCount(SlotID(1)),
		hero->getStackCount(SlotID(2)), hero->getStackCount(SlotID(3)),
		hero->getStackCount(SlotID(4)), hero->getStackCount(SlotID(5)),
		hero->getStackCount(SlotID(6))};

	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;
	const auto stockBefore = town->creatures.front().first;
	const auto submit = [&](int32_t amount, uint32_t requestId)
	{
		RecruitCreatures request(town->id, hero->id, pikeman, amount, 0);
		request.player = player;
		request.requestID = requestId;
		handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);
	};

	submit(1, 503);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	for(size_t slot = 0; slot < fullArmy.size(); ++slot)
		EXPECT_EQ(hero->getStackCount(SlotID(slot)), fullArmy[slot] + (slot == 0 ? 1 : 0));
	EXPECT_EQ(town->creatures.front().first, stockBefore - 1);
	const auto resourcesAfterPurchase = resourcesBefore - town->getRecruitmentCost(pikeman);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesAfterPurchase);
	expectOversizedEfficiency(*hero, SlotID(0));

	server.responses.clear();
	hero->setStackCount(SlotID(0), capacity->capacity - 1);
	const auto partiallyAvailableArmy = std::array<int32_t, GameConstants::ARMY_SIZE>{
		hero->getStackCount(SlotID(0)), hero->getStackCount(SlotID(1)),
		hero->getStackCount(SlotID(2)), hero->getStackCount(SlotID(3)),
		hero->getStackCount(SlotID(4)), hero->getStackCount(SlotID(5)),
		hero->getStackCount(SlotID(6))};
	gameState()->getPlayerState(player)->resources[EGameResID::GOLD] = 0;
	const auto resourcesBeforeRejection = gameState()->getPlayerState(player)->resources;
	submit(2, 504); // available creatures, but insufficient Gold
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	for(size_t slot = 0; slot < partiallyAvailableArmy.size(); ++slot)
		EXPECT_EQ(hero->getStackCount(SlotID(slot)), partiallyAvailableArmy[slot]);
	EXPECT_EQ(town->creatures.front().first, stockBefore - 1);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBeforeRejection);
	server.responses.clear();
	town->creatures.front().first = 0;
	submit(2, 505); // an empty dwelling cannot create creatures or spend resources
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	for(size_t slot = 0; slot < partiallyAvailableArmy.size(); ++slot)
		EXPECT_EQ(hero->getStackCount(SlotID(slot)), partiallyAvailableArmy[slot]);
	EXPECT_EQ(town->creatures.front().first, 0u);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBeforeRejection);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, RecruitmentRejectsWhenNoMatchingOrEmptySlotExists)
{
	ASSERT_TRUE(startRecruitmentAdmissionMap());
	const PlayerColor player(0);
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const std::array<CreatureID, GameConstants::ARMY_SIZE> armyCreatures = {
		CreatureID(CreatureID::decode("core:archer")),
		CreatureID(CreatureID::decode("core:swordsman")),
		CreatureID(CreatureID::decode("core:griffin")),
		CreatureID(CreatureID::decode("core:monk")),
		CreatureID(CreatureID::decode("core:cavalier")),
		CreatureID(CreatureID::decode("core:angel")),
		CreatureID(CreatureID::decode("core:centaur"))};
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	hero->clearSlots();
	for(size_t slot = 0; slot < armyCreatures.size(); ++slot)
		ASSERT_TRUE(hero->setCreature(SlotID(slot), armyCreatures[slot], 1));
	ASSERT_EQ(hero->stacksCount(), GameConstants::ARMY_SIZE);
	EXPECT_FALSE(hero->getSlotFor(pikeman).validSlot());

	std::array<int32_t, GameConstants::ARMY_SIZE> armyBefore{};
	for(size_t slot = 0; slot < armyBefore.size(); ++slot)
		armyBefore[slot] = hero->getStackCount(SlotID(slot));
	const auto stockBefore = town->creatures.front().first;
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;

	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	RecruitCreatures request(town->id, hero->id, pikeman, 1, 0);
	request.player = player;
	request.requestID = 506;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);

	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	for(size_t slot = 0; slot < armyBefore.size(); ++slot)
		EXPECT_EQ(hero->getStackCount(SlotID(slot)), armyBefore[slot]);
	EXPECT_EQ(town->creatures.front().first, stockBefore);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, UncappedTownArmyRecruitmentKeepsFirstDuplicateStack)
{
	ASSERT_TRUE(startRecruitmentAdmissionMap());
	const PlayerColor player(0);
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	auto * town = recruitmentTown;
	// Direct town-army recruitment is the active-profile nonhero control. With
	// no hero visiting, it retains the engine's legacy first-matching-slot rule.
	town->setVisitingHero(nullptr);
	ASSERT_TRUE(town->setCreature(SlotID(0), pikeman, 17));
	ASSERT_TRUE(town->setCreature(SlotID(1), pikeman, 2));
	const auto stockBefore = town->creatures.front().first;
	const auto unitCost = town->getRecruitmentCost(pikeman);
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;

	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	RecruitCreatures request(town->id, town->id, pikeman, 1, 0);
	request.player = player;
	request.requestID = 507;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);

	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(town->getStackCount(SlotID(0)), 18);
	EXPECT_EQ(town->getStackCount(SlotID(1)), 2);
	EXPECT_EQ(town->creatures.front().first, stockBefore - 1);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore - unitCost);
}

TEST_F(LegacyLeadershipAdmissionTest, LegacyRecruitmentRetainsFirstMatchingSlotBehavior)
{
	ASSERT_TRUE(startRecruitmentAdmissionMap());
	const PlayerColor player(0);
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	EXPECT_FALSE(hero->getLeadershipSlotCapacity(pikeman));
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, 17));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, 2));
	const auto stockBefore = town->creatures.front().first;
	const auto unitCost = town->getRecruitmentCost(pikeman);
	const auto resourcesBefore = gameState()->getPlayerState(player)->resources;

	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	RecruitCreatures request(town->id, hero->id, pikeman, 1, 0);
	request.player = player;
	request.requestID = 505;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);

	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 18);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	EXPECT_EQ(town->creatures.front().first, stockBefore - 1);
	EXPECT_EQ(gameState()->getPlayerState(player)->resources, resourcesBefore - unitCost);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, ExactOneCreatureMergeIntoOccupiedGarrisonCannotEmptyHero)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town({12, 12, 0}, faction("core:castle"), player)
		.townGarrison({{pikeman, 4}})
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.heroGarrison({{pikeman, 1}});
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * garrison = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(garrison, nullptr);
	garrison->setVisitingHero(hero);
	ASSERT_TRUE(hero->needsLastStack());
	ASSERT_EQ(hero->getStackCount(SlotID(0)), 1);
	ASSERT_EQ(garrison->getStackCount(SlotID(0)), 4);

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	ArrangeStacks mergeLastCreature(2, SlotID(0), SlotID(0), hero->id, garrison->id, 0);
	mergeLastCreature.player = player;
	mergeLastCreature.requestID = 56;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, mergeLastCreature);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), 1);
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), 4);
	EXPECT_EQ(hero->getStackCount(SlotID(0)) + garrison->getStackCount(SlotID(0)), 5);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	ASSERT_EQ(server.infoWindows.size(), 1u);
	EXPECT_EQ(server.infoWindows.back().player, player);
	EXPECT_EQ(server.infoWindows.back().type, EInfoWindowMode::MODAL);
	EXPECT_EQ(server.infoWindows.back().text,
		MetaString::createFromTextID("core.tcommand.5").toString(LIBRARY->generaltexth.get()));
	EXPECT_EQ(server.systemMessages, 0);
	EXPECT_EQ(server.rebalancePacks, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, WholeStackDragIntoEmptyHeroSlotTransfersAllCreaturesAboveCoordinationThreshold)
{
	const CreatureID dendroidGuard(CreatureID::decode("core:dendroidGuard"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.town({12, 12, 0}, faction("core:rampart"), PlayerColor(0))
		.townGarrison({{dendroidGuard, 25}})
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	auto * garrison = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(garrison, nullptr);
	garrison->setVisitingHero(hero);
	hero->clearSlots();
	ASSERT_TRUE(garrison->hasStackAtSlot(SlotID(0)));
	ASSERT_FALSE(hero->hasStackAtSlot(SlotID(0)));
	const auto capacity = coordination(*hero, dendroidGuard);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->capacity, 0);
	ASSERT_LT(capacity->capacity, garrison->getStackCount(SlotID(0)));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));
	// The exchange UI sends the clicked empty hero destination first and the
	// previously selected garrison source second.
	ArrangeStacks drag(1, SlotID(0), SlotID(0), hero->id, garrison->id, 0);
	drag.player = PlayerColor(0);
	drag.requestID = 49;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, drag);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), 25);
	EXPECT_FALSE(garrison->hasStackAtSlot(SlotID(0)));
	expectOversizedEfficiency(*hero, SlotID(0));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, WholeStackDragRejectsTwoEmptySlotsWithoutMutation)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.town({12, 12, 0}, faction("core:rampart"), PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	auto * garrison = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(garrison, nullptr);
	garrison->setVisitingHero(hero);
	hero->clearSlots();
	ASSERT_TRUE(hero->slotEmpty(SlotID(0)));
	ASSERT_TRUE(garrison->slotEmpty(SlotID(0)));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));
	// Empty hero destination first exercises the same branch as the reported UI
	// route while proving a missing garrison source is rejected safely.
	ArrangeStacks emptyDrag(1, SlotID(0), SlotID(0), hero->id, garrison->id, 0);
	emptyDrag.player = PlayerColor(0);
	emptyDrag.requestID = 51;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, emptyDrag);

	EXPECT_TRUE(hero->slotEmpty(SlotID(0)));
	EXPECT_TRUE(garrison->slotEmpty(SlotID(0)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 1);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, LastHeroCreatureDragToEmptyGarrisonReportsGameplayReason)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town({12, 12, 0}, faction("core:castle"), player)
		.hero({5, 5, 0}, heroType("core:christian"), player);
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * garrison = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(garrison, nullptr);
	garrison->setVisitingHero(hero);
	hero->clearSlots();
	ASSERT_TRUE(hero->needsLastStack());
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, 1));
	ASSERT_TRUE(garrison->slotEmpty(SlotID(0)));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	// Match the ordinary whole-stack drag intent with the empty garrison target
	// first. The server must reject this without receiving a zero-count split.
	ArrangeStacks drag(1, SlotID(0), SlotID(0), garrison->id, hero->id, 0);
	drag.player = player;
	drag.requestID = 52;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, drag);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), 1);
	EXPECT_TRUE(garrison->slotEmpty(SlotID(0)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)) + garrison->getStackCount(SlotID(0)), 1);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	ASSERT_EQ(server.infoWindows.size(), 1u);
	EXPECT_EQ(server.infoWindows.back().player, player);
	EXPECT_EQ(server.infoWindows.back().type, EInfoWindowMode::MODAL);
	EXPECT_EQ(server.infoWindows.back().text,
		MetaString::createFromTextID("core.tcommand.5").toString(LIBRARY->generaltexth.get()));
	EXPECT_EQ(server.systemMessages, 0);
	EXPECT_EQ(server.rebalancePacks, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, LastHeroStackDragToEmptyGarrisonTransfersAllButOne)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town({12, 12, 0}, faction("core:castle"), player)
		.hero({5, 5, 0}, heroType("core:christian"), player);
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * garrison = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(garrison, nullptr);
	garrison->setVisitingHero(hero);
	hero->clearSlots();
	ASSERT_TRUE(hero->needsLastStack());
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, 4));
	ASSERT_TRUE(garrison->slotEmpty(SlotID(0)));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	ArrangeStacks drag(1, SlotID(0), SlotID(0), garrison->id, hero->id, 0);
	drag.player = player;
	drag.requestID = 55;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, drag);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), 1);
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), 3);
	EXPECT_EQ(hero->getStackCount(SlotID(0)) + garrison->getStackCount(SlotID(0)), 4);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
	EXPECT_EQ(server.rebalancePacks, 1);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, LastHeroStackMoveToEmptyHeroSlotTransfersAllButOneRegardlessOfCoordination)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const PlayerColor player(0);
	const int3 townPosition(12, 12, 0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town(townPosition, faction("core:castle"), player)
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.hero({6, 6, 0}, heroType("core:valeska"), player);
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto heroes = findAll<CGHeroInstance>();
	ASSERT_NE(town, nullptr);
	ASSERT_EQ(heroes.size(), 2u);
	auto * destination = heroes[0];
	auto * source = heroes[1];
	destination->clearSlots();
	source->clearSlots();
	ASSERT_TRUE(source->needsLastStack());
	SetHeroesInTown setHeroes;
	setHeroes.tid = town->id;
	setHeroes.visiting = destination->id;
	setHeroes.garrison = source->id;
	gameState()->apply(setHeroes);

	const auto capacity = coordination(*destination, pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->capacity, 1);
	// Leadership permits the entire transfer; only the last-creature rule limits it.
	const TQuantity sourceCount = capacity->capacity + 5;
	ASSERT_TRUE(source->setCreature(SlotID(0), pikeman, sourceCount));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	// As in the exchange UI, send the clicked empty destination before the
	// selected source. The server reserves exactly one creature.
	ArrangeStacks drag(1, SlotID(0), SlotID(0), destination->id, source->id, 0);
	drag.player = player;
	drag.requestID = 53;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, drag);

	EXPECT_EQ(destination->getStackCount(SlotID(0)), sourceCount - 1);
	EXPECT_EQ(source->getStackCount(SlotID(0)), 1);
	expectOversizedEfficiency(*destination, SlotID(0));
	EXPECT_EQ(destination->getStackCount(SlotID(0)) + source->getStackCount(SlotID(0)), sourceCount);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
	EXPECT_EQ(server.rebalancePacks, 1);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, StaleLastStackMoveToEmptyGarrisonDoesNotMutate)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town({12, 12, 0}, faction("core:castle"), player)
		.hero({5, 5, 0}, heroType("core:christian"), player);
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(player);
	auto * garrison = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(garrison, nullptr);
	garrison->setVisitingHero(hero);
	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, 2));
	const TQuantity expectedGarrisonCount = garrison->getStackCount(SlotID(0));
	hero->eraseStack(SlotID(0)); // The source vanished after the drag request was built.

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	ArrangeStacks stale(1, SlotID(0), SlotID(0), garrison->id, hero->id, 0);
	stale.player = player;
	stale.requestID = 54;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, stale);

	EXPECT_TRUE(hero->slotEmpty(SlotID(0)));
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), expectedGarrisonCount);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	ASSERT_EQ(server.systemMessageTexts.size(), 1u);
	EXPECT_NE(server.systemMessageTexts.back().find("No stack to move!"), std::string::npos);
	EXPECT_EQ(server.systemMessageTexts.back().find("No creatures to split"), std::string::npos);
	EXPECT_EQ(server.rebalancePacks, 0);
}

TEST_F(LegacyLeadershipAdmissionTest, OrdinaryMergeRemainsUncappedWithoutSavedLeadershipRules)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.heroGarrison({{pikeman, 1000}, {pikeman, 2}});
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	EXPECT_FALSE(hero->getLeadershipSlotCapacity(pikeman));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));
	ArrangeStacks merge(2, SlotID(1), SlotID(0), hero->id, hero->id, 0);
	merge.player = PlayerColor(0);
	merge.requestID = 50;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, merge);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), 1002);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, NumericSplitRejectsNegativeDeltaAndUnavailableUnitsButAllowsOversizedStacks)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.heroGarrison({{pikeman, 17}, {pikeman, 2}})
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto capacity = coordination(*hero, pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_EQ(hero->getCapabilityRules()["rulesetVersion"].Integer(), 7);
	hero->setStackCount(SlotID(0), static_cast<TQuantity>(capacity->capacity));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));

	// An explicit numeric request that lowers the destination's current count
	// is malformed/stale, not a reverse transfer.
	ArrangeStacks negativeDelta(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity->capacity - 1);
	negativeDelta.player = PlayerColor(0);
	negativeDelta.requestID = 44;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, negativeDelta);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);

	// A zero-delta request is a successful no-op and emits no state pack.
	server.responses.clear();
	server.systemMessages = 0;
	ArrangeStacks zeroDelta(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity->capacity);
	zeroDelta.player = PlayerColor(0);
	zeroDelta.requestID = 45;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, zeroDelta);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);
	EXPECT_EQ(server.systemMessages, 0);

	// Numeric requests remain exact. An unavailable third creature is rejected
	// without mutation; an available pair may exceed the coordination threshold.
	hero->setStackCount(SlotID(0), capacity->capacity - 1);
	server.responses.clear();
	server.systemMessages = 0;
	ArrangeStacks unavailable(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity->capacity + 2);
	unavailable.player = PlayerColor(0);
	unavailable.requestID = 46;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, unavailable);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity - 1);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);
	server.responses.clear();
	server.systemMessages = 0;
	ArrangeStacks overCapacity(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity->capacity + 1);
	overCapacity.player = PlayerColor(0);
	overCapacity.requestID = 47;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, overCapacity);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 1);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 1);
	EXPECT_EQ(server.systemMessages, 0);
	// Leadership is not a count cap, but the engine's integer limit remains.
	ASSERT_TRUE(gameState()->actingPlayers.contains(PlayerColor(0)));
	hero->setStackCount(SlotID(0), std::numeric_limits<TQuantity>::max());
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, 1));
	server.responses.clear();
	ArrangeStacks overflow(2, SlotID(1), SlotID(0), hero->id, hero->id, 0);
	overflow.player = PlayerColor(0);
	overflow.requestID = 48;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, overflow);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), std::numeric_limits<TQuantity>::max());
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 1);
	EXPECT_EQ(server.rebalancePacks, 1);

}

TEST_F(NewHorizonsLeadershipAdmissionTest, StaleNumericSplitDoesNotMutateArmy)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.heroGarrison({{pikeman, 10}, {pikeman, 2}});
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const TQuantity destinationBefore = hero->getStackCount(SlotID(0));
	hero->eraseStack(SlotID(1)); // the client request was built before this state change

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));
	ArrangeStacks stale(3, SlotID(1), SlotID(0), hero->id, hero->id, destinationBefore + 1);
	stale.player = PlayerColor(0);
	stale.requestID = 47;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, stale);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), destinationBefore);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, CrossHeroMergeKeepsRequiredLastCreatureWithoutACoordinationCap)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const PlayerColor player(0);
	const int3 townPosition(12, 12, 0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town(townPosition, faction("core:castle"), player)
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.hero({6, 6, 0}, heroType("core:valeska"), player);
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto heroes = findAll<CGHeroInstance>();
	ASSERT_NE(town, nullptr);
	ASSERT_EQ(heroes.size(), 2u);
	auto * destination = heroes[0];
	auto * source = heroes[1];
	destination->clearSlots();
	source->clearSlots();
	const auto capacity = coordination(*destination, pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->capacity, 1);
	ASSERT_TRUE(destination->setCreature(SlotID(0), pikeman, static_cast<TQuantity>(capacity->capacity + 5)));
	ASSERT_TRUE(source->setCreature(SlotID(0), pikeman, 2));
	SetHeroesInTown setHeroes;
	setHeroes.tid = town->id;
	setHeroes.visiting = destination->id;
	setHeroes.garrison = source->id;
	gameState()->apply(setHeroes);

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	ArrangeStacks merge(2, SlotID(0), SlotID(0), source->id, destination->id, 0);
	merge.player = player;
	merge.requestID = 48;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, merge);

	EXPECT_EQ(destination->getStackCount(SlotID(0)), capacity->capacity + 6);
	expectOversizedEfficiency(*destination, SlotID(0));
	EXPECT_EQ(source->getStackCount(SlotID(0)), 1);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, BulkMergeCombinesAllMatchingStacksAboveCoordinationThreshold)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto capacity = coordination(*hero, pikeman);
	ASSERT_TRUE(capacity);
	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, capacity->capacity - 1));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, 2));
	ASSERT_TRUE(hero->setCreature(SlotID(2), pikeman, 3));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));
	BulkMergeStacks merge(hero->id, SlotID(0));
	merge.player = PlayerColor(0);
	merge.requestID = 49;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, merge);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity->capacity + 4);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(2)));
	expectOversizedEfficiency(*hero, SlotID(0));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, GarrisonSwapAcceptsOversizedTownStacksAndPreservesAllCreatures)
{
	const CreatureID imp(CreatureID::decode("core:imp"));
	const CreatureID gog(CreatureID::decode("core:gog"));
	const PlayerColor player(0);
	const int3 townPosition(12, 12, 0);

	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town(townPosition, faction("core:inferno"), player)
		.townGarrison({{imp, 1}, {gog, 1}})
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.heroGarrison({});
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(town, nullptr);
	ASSERT_NE(hero, nullptr);

	// This is the state that makes Nullkiller consider moving the visiting hero
	// into the empty garrison. Keep an oversized town stack to verify that
	// army transfer preserves its complete count and the town/hero links.
	ChangeObjPos moveHero;
	moveHero.objid = hero->id;
	moveHero.nPos = town->visitablePos();
	moveHero.initiator = player;
	gameState()->apply(moveHero);
	SetHeroesInTown setHeroes;
	setHeroes.tid = town->id;
	setHeroes.visiting = hero->id;
	setHeroes.garrison = ObjectInstanceID::NONE;
	gameState()->apply(setHeroes);

	const auto capacity = coordination(*hero, gog);
	ASSERT_TRUE(capacity);
	town->setStackCount(SlotID(1), capacity->capacity + 1);

	const auto townArmyBefore = snapshotArmy(*town);
	const auto heroArmyBefore = snapshotArmy(*hero);
	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);

	GarrisonHeroSwap request(town->id);
	request.player = player;
	request.requestID = 43;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, request);

	EXPECT_TRUE(snapshotArmy(*town).empty());
	EXPECT_EQ(hero->stacksCount(), heroArmyBefore.size() + townArmyBefore.size());
	// An empty authored hero army rolls a starting army, which can occupy
	// more than one slot. Preserve every original stack and locate incoming
	// creatures by identity instead of assuming the roll left slots 1/2 free.
	for(const auto & [slot, creature, count] : heroArmyBefore)
	{
		ASSERT_TRUE(hero->hasStackAtSlot(SlotID(slot)));
		EXPECT_EQ(hero->getCreature(SlotID(slot))->getId(), CreatureID(creature));
		EXPECT_EQ(hero->getStackCount(SlotID(slot)), count);
	}
	for(const auto & [slot, creature, count] : townArmyBefore)
	{
		const auto destination = hero->getSlotFor(CreatureID(creature));
		ASSERT_TRUE(hero->hasStackAtSlot(destination));
		EXPECT_EQ(hero->getCreature(destination)->getId(), CreatureID(creature));
		EXPECT_EQ(hero->getStackCount(destination), count);
	}
	expectOversizedEfficiency(*hero, hero->getSlotFor(gog));
	EXPECT_EQ(town->getVisitingHero(), nullptr);
	EXPECT_EQ(town->getGarrisonHero(), hero);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
}

TEST_F(NewHorizonsLeadershipAdmissionTest, WizardMageSurplusTransferThenGarrisonSwapUsesAuthoritativeRequests)
{
	const CreatureID mage(CreatureID::decode("core:mage"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.playerActive(PlayerColor(1))
		.town({12, 12, 0}, faction("core:tower"), player)
		.townGarrison({{mage, 1}})
		.hero({5, 5, 0}, heroType("core:solmyr"), player)
		.heroExperience(0)
		.heroGarrison({{mage, 2}})
		// Army transfers check victory. Keep an opponent in play so the first
		// accepted request does not end this fixture before the garrison swap.
		.town({26, 26, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(town, nullptr);
	ASSERT_NE(hero, nullptr);
	ChangeObjPos moveHero;
	moveHero.objid = hero->id;
	moveHero.nPos = town->visitablePos();
	moveHero.initiator = player;
	gameState()->apply(moveHero);
	SetHeroesInTown setHeroes;
	setHeroes.tid = town->id;
	setHeroes.visiting = hero->id;
	setHeroes.garrison = ObjectInstanceID::NONE;
	gameState()->apply(setHeroes);

	const auto capacity = coordination(*hero, mage);
	ASSERT_TRUE(capacity);
	ASSERT_EQ(capacity->effectiveLeadership, 650);
	ASSERT_EQ(capacity->requirement, 300);
	ASSERT_EQ(capacity->capacity, 2);
	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);

	// The client preflight accepts an oversized full merge without enforcing a count cap.
	EXPECT_TRUE(newHorizonsHeroes::canMergeArmies(town, hero));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 2);
	EXPECT_EQ(town->getStackCount(SlotID(0)), 1);
	EXPECT_EQ(hero->stacksCount(), 1);
	EXPECT_EQ(town->stacksCount(), 1);
	EXPECT_EQ(town->getVisitingHero(), hero);
	EXPECT_EQ(town->getGarrisonHero(), nullptr);
	EXPECT_TRUE(server.responses.empty());
	EXPECT_EQ(server.rebalancePacks, 0);
	EXPECT_FALSE(server.hasLeadershipLimitMessage());

	// Ordinary transfer-window drag: move the town Mage to an empty hero slot.
	ArrangeStacks transfer(1, SlotID(1), SlotID(0), hero->id, town->id, 0);
	transfer.player = player;
	transfer.requestID = 81;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, transfer);
	ASSERT_EQ(server.responses.size(), 1u);
	ASSERT_EQ(server.responses.back().requestID, transfer.requestID);
	ASSERT_TRUE(server.responses.back().result);
	ASSERT_TRUE(server.playerEndsGamePacks.empty());
	ASSERT_TRUE(gameState()->actingPlayers.contains(player));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 2);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 1);
	EXPECT_EQ(town->stacksCount(), 0);
	EXPECT_EQ(town->getVisitingHero(), hero);
	EXPECT_EQ(town->getGarrisonHero(), nullptr);
	ASSERT_TRUE(newHorizonsHeroes::canMergeArmies(town, hero));

	GarrisonHeroSwap swap(town->id);
	swap.player = player;
	swap.requestID = 82;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, swap);
	ASSERT_EQ(server.responses.size(), 2u);
	ASSERT_EQ(server.responses.back().requestID, swap.requestID);
	ASSERT_TRUE(server.responses.back().result);
	EXPECT_EQ(town->getVisitingHero(), nullptr);
	EXPECT_EQ(town->getGarrisonHero(), hero);
	EXPECT_EQ(hero->getOwner(), player);
	EXPECT_EQ(town->getOwner(), player);
	EXPECT_EQ(town->stacksCount(), 0);
	EXPECT_EQ(hero->stacksCount(), 2);
	EXPECT_EQ(hero->getCreature(SlotID(0))->getId(), mage);
	EXPECT_EQ(hero->getCreature(SlotID(1))->getId(), mage);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 2);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 1);
	EXPECT_EQ(hero->getStackCount(SlotID(0)) + hero->getStackCount(SlotID(1)), 3);
	EXPECT_EQ(server.systemMessages, 0);
	EXPECT_FALSE(server.hasLeadershipLimitMessage());
	EXPECT_EQ(server.garrisonDialogs, 0); // The local UI did not invent a query.
}

TEST_F(NewHorizonsLeadershipSaveTransferTest, RestoredWizardMageTransferAndGarrisonSwapPreserveEfficiencyRulesAndLinks)
{
	const CreatureID mage(CreatureID::decode("core:mage"));
	const PlayerColor player(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.playerActive(PlayerColor(1))
		.town({12, 12, 0}, faction("core:tower"), player)
		.townGarrison({{mage, 1}})
		.hero({5, 5, 0}, heroType("core:solmyr"), player)
		.heroExperience(0)
		.heroGarrison({{mage, 2}})
		// Keep the game active after both accepted army operations.
		.town({26, 26, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(town, nullptr);
	ASSERT_NE(hero, nullptr);
	const ObjectInstanceID townId = town->id;
	const ObjectInstanceID heroId = hero->id;
	ChangeObjPos moveHero;
	moveHero.objid = heroId;
	moveHero.nPos = town->visitablePos();
	moveHero.initiator = player;
	gameState()->apply(moveHero);
	SetHeroesInTown setHeroes;
	setHeroes.tid = townId;
	setHeroes.visiting = heroId;
	setHeroes.garrison = ObjectInstanceID::NONE;
	gameState()->apply(setHeroes);
	gameState()->actingPlayers.insert(player);
	const JsonNode capturedCapabilities = hero->getCapabilityRules();

	ASSERT_NO_FATAL_FAILURE(expectWizardCoordination(*hero, mage, capturedCapabilities));
	ASSERT_EQ(town->getVisitingHero(), hero);
	ASSERT_EQ(hero->getVisitedTown(), town);
	ASSERT_FALSE(hero->isGarrisoned());
	ASSERT_EQ(hero->getStackCount(SlotID(0)), 2);
	ASSERT_EQ(town->getStackCount(SlotID(0)), 1);
	const auto heroArmyBefore = snapshotArmy(*hero);
	const auto townArmyBefore = snapshotArmy(*town);

	// Preserve the live visiting link in the actual whole-world snapshot.
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * restoredHero = restored->getHero(heroId);
	const auto * restoredTown = restored->getTown(townId);
	ASSERT_NE(restoredHero, nullptr);
	ASSERT_NE(restoredTown, nullptr);
	ASSERT_NE(restoredHero, hero);
	ASSERT_NE(restoredTown, town);
	ASSERT_NO_FATAL_FAILURE(expectWizardCoordination(*restoredHero, mage, capturedCapabilities));
	ASSERT_EQ(snapshotArmy(*restoredHero), heroArmyBefore);
	ASSERT_EQ(snapshotArmy(*restoredTown), townArmyBefore);
	ASSERT_EQ(restoredTown->getVisitingHero(), restoredHero);
	ASSERT_EQ(restoredTown->getGarrisonHero(), nullptr);
	ASSERT_EQ(restoredHero->getVisitedTown(), restoredTown);
	ASSERT_FALSE(restoredHero->isGarrisoned());
	ASSERT_TRUE(restored->actingPlayers.contains(player));
	EXPECT_TRUE(newHorizonsHeroes::canMergeArmies(restoredTown, restoredHero));

	LeadershipRecordingServer restoredServer(restored);
	CGameHandler restoredHandler(restoredServer, restored);
	// A separate-slot transfer remains legal even when a complete merge is also legal.
	ArrangeStacks transfer(1, SlotID(1), SlotID(0), heroId, townId, 0);
	transfer.player = player;
	transfer.requestID = 91;
	restoredHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, transfer);
	ASSERT_EQ(restoredServer.responses.size(), 1u);
	EXPECT_EQ(restoredServer.responses.back().requestID, transfer.requestID);
	ASSERT_TRUE(restoredServer.responses.back().result);
	EXPECT_EQ(restoredServer.rebalancePacks, 1);
	ASSERT_EQ(restoredHero->stacksCount(), 2);
	EXPECT_EQ(restoredHero->getStackCount(SlotID(0)), 2);
	EXPECT_EQ(restoredHero->getStackCount(SlotID(1)), 1);
	EXPECT_EQ(restoredHero->getCreature(SlotID(0))->getId(), mage);
	EXPECT_EQ(restoredHero->getCreature(SlotID(1))->getId(), mage);
	EXPECT_EQ(restoredTown->stacksCount(), 0);
	EXPECT_EQ(restoredTown->getVisitingHero(), restoredHero);
	EXPECT_EQ(restoredHero->getVisitedTown(), restoredTown);

	GarrisonHeroSwap swap(townId);
	swap.player = player;
	swap.requestID = 92;
	restoredHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, swap);
	ASSERT_EQ(restoredServer.responses.size(), 2u);
	EXPECT_EQ(restoredServer.responses.back().requestID, swap.requestID);
	ASSERT_TRUE(restoredServer.responses.back().result);
	ASSERT_EQ(restoredTown->getVisitingHero(), nullptr);
	ASSERT_EQ(restoredTown->getGarrisonHero(), restoredHero);
	ASSERT_EQ(restoredHero->getVisitedTown(), restoredTown);
	ASSERT_TRUE(restoredHero->isGarrisoned());
	EXPECT_EQ(restoredServer.rebalancePacks, 1);
	EXPECT_TRUE(restoredServer.playerEndsGamePacks.empty());
	EXPECT_EQ(restoredServer.systemMessages, 0);
	EXPECT_FALSE(restoredServer.hasLeadershipLimitMessage());
	EXPECT_EQ(restoredServer.garrisonDialogs, 0);
	const auto transferredArmy = snapshotArmy(*restoredHero);

	// Restore the changed hero/town relation without reattaching either object.
	auto reloaded = std::make_shared<CGameState>();
	reloaded->preInit(LIBRARY);
	reloaded->loadFromMemory(restored->saveToMemory());
	const auto * reloadedHero = reloaded->getHero(heroId);
	const auto * reloadedTown = reloaded->getTown(townId);
	ASSERT_NE(reloadedHero, nullptr);
	ASSERT_NE(reloadedTown, nullptr);
	ASSERT_NE(reloadedHero, restoredHero);
	ASSERT_NE(reloadedTown, restoredTown);
	ASSERT_NO_FATAL_FAILURE(expectWizardCoordination(*reloadedHero, mage, capturedCapabilities));
	ASSERT_EQ(snapshotArmy(*reloadedHero), transferredArmy);
	ASSERT_EQ(reloadedTown->stacksCount(), 0);
	ASSERT_EQ(reloadedTown->getVisitingHero(), nullptr);
	ASSERT_EQ(reloadedTown->getGarrisonHero(), reloadedHero);
	ASSERT_EQ(reloadedHero->getVisitedTown(), reloadedTown);
	ASSERT_TRUE(reloadedHero->isGarrisoned());
	ASSERT_EQ(reloadedHero->getOwner(), player);
	ASSERT_EQ(reloadedTown->getOwner(), player);
	ASSERT_TRUE(reloaded->actingPlayers.contains(player));

	LeadershipRecordingServer reloadedServer(reloaded);
	CGameHandler reloadedHandler(reloadedServer, reloaded);
	// Full combination remains legal after the second restoration and preserves all creatures.
	ArrangeStacks noFit(2, SlotID(1), SlotID(0), heroId, heroId, 0);
	noFit.player = player;
	noFit.requestID = 93;
	reloadedHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, noFit);
	ASSERT_EQ(reloadedServer.responses.size(), 1u);
	EXPECT_EQ(reloadedServer.responses.back().requestID, noFit.requestID);
	EXPECT_TRUE(reloadedServer.responses.back().result);
	EXPECT_EQ(reloadedHero->stacksCount(), 1);
	EXPECT_EQ(reloadedHero->getCreature(SlotID(0))->getId(), mage);
	EXPECT_EQ(reloadedHero->getStackCount(SlotID(0)), 3);
	expectOversizedEfficiency(*reloadedHero, SlotID(0));
	EXPECT_EQ(reloadedTown->stacksCount(), 0);
	EXPECT_EQ(reloadedServer.rebalancePacks, 1);
	EXPECT_FALSE(reloadedServer.hasLeadershipLimitMessage());
	EXPECT_EQ(reloadedTown->getGarrisonHero(), reloadedHero);
	EXPECT_EQ(reloadedHero->getVisitedTown(), reloadedTown);
	EXPECT_TRUE(reloadedHero->isGarrisoned());
	EXPECT_EQ(reloadedHero->getStackCount(SlotID(0)) + reloadedHero->getStackCount(SlotID(1)), 3);
	EXPECT_TRUE(reloadedServer.playerEndsGamePacks.empty());
	EXPECT_EQ(reloadedServer.garrisonDialogs, 0);
}
}
