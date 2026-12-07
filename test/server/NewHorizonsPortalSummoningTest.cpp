/*
 * NewHorizonsPortalSummoningTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later
 */
#include "StdInc.h"

#include <gtest/gtest.h>

#include "battles/FullGameSnapshotTypes.h"

#include "../../lib/GameConstants.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/ResourceSet.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/ESerializationVersion.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../server/CGameHandler.h"
#include "../../server/queries/MapQueries.h"
#include "../../server/queries/QueriesProcessor.h"
#include "../../server/queries/VisitQueries.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyH3MBuilder.h"
#include "../mock/TinyMapGameTest.h"

namespace
{
const PlayerColor PLAYER(0);
const PlayerColor OTHER_PLAYER(1);

CreatureID creature(const char * id)
{
	return CreatureID(CreatureID::decode(id));
}

class NewHorizonsPortalSummoningTest : public TinyMapGameTest
{
protected:
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
	}

	void startGame()
	{
		const FactionID dungeon(FactionID::decode("core:dungeon"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PLAYER)
			.town({12, 12, 0}, dungeon, PLAYER)
			.town({12, 24, 0}, dungeon, PLAYER)
			.hero({4, 7, 0}, HeroTypeID(HeroTypeID::decode("core:christian")), PLAYER)
			.hero({4, 25, 0}, HeroTypeID(HeroTypeID::decode("core:valeska")), PLAYER)
			// Subtype 56 is the core Pikeman external dwelling used by the
			// existing Recruitment Muster server fixture.
			.dwelling({8, 8, 0}, MapObjectSubID(56), PLAYER)
			.dwelling({8, 17, 0}, MapObjectSubID(56), PLAYER);
		startWithMap(std::move(builder));

		town = expectAt<CGTownInstance>({12, 12, 0});
		town2 = expectAt<CGTownInstance>({12, 24, 0});
		hero = findHeroAt({4, 7, 0});
		remoteHero = findHeroAt({4, 25, 0});
		source = expectAt<CGDwelling>({8, 8, 0});
		source2 = expectAt<CGDwelling>({8, 17, 0});
		ASSERT_NE(town, nullptr);
		ASSERT_NE(town2, nullptr);
		ASSERT_NE(hero, nullptr);
		ASSERT_NE(remoteHero, nullptr);
		ASSERT_NE(source, nullptr);
		ASSERT_NE(source2, nullptr);
		ASSERT_EQ(source->ID, Obj::CREATURE_GENERATOR1);
		ASSERT_EQ(source2->ID, Obj::CREATURE_GENERATOR1);

		// Dungeon special3 is the faction's Portal of Summoning. It now uses the
		// Castle Gate teleport and no longer has the recruitment subtype.
		town->addBuilding(BuildingID::SPECIAL_3);
		town2->addBuilding(BuildingID::SPECIAL_3);
		ASSERT_TRUE(town->hasBuilt(BuildingSubID::CASTLE_GATE));
		ASSERT_TRUE(town2->hasBuilt(BuildingSubID::CASTLE_GATE));
		ASSERT_FALSE(town->hasBuilt(BuildingSubID::PORTAL_OF_SUMMONING));

		griffin = creature("core:griffin");
		pikeman = creature("core:pikeman");
		source->creatures = {{20, {griffin}}};
		source2->creatures = {{20, {pikeman}}};
		gameState()->getPlayerState(PLAYER)->resources[EGameResID::GOLD] = 100000;
	}

	CGTownInstance * town = nullptr;
	CGTownInstance * town2 = nullptr;
	CGHeroInstance * hero = nullptr;
	CGHeroInstance * remoteHero = nullptr;
	CGDwelling * source = nullptr;
	CGDwelling * source2 = nullptr;
	CreatureID griffin = CreatureID::NONE;
	CreatureID pikeman = CreatureID::NONE;
};

class NewHorizonsGovernedDwellingRecruitmentTest : public NewHorizonsPortalSummoningTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		NewHorizonsPortalSummoningTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
	}

	void startDevelopedGame()
	{
		NewHorizonsPortalSummoningTest::startGame();
		town->removeBuilding(BuildingID::SPECIAL_3);
		ASSERT_FALSE(town->hasBuilt(BuildingSubID::CASTLE_GATE));
		ASSERT_EQ(map()->governorJurisdictionTown(source->visitablePos()), town->id);
		ASSERT_NE(map()->governorJurisdictionTown(source->visitablePos()), town2->id);
		map()->storeGovernorDevelopment(source->id, 2);
		ASSERT_TRUE(townRecruitmentOffers::canRecruitAtGoverningTown(*source, *town));
	}
};
}

// Owner decision 2026-12-07: the Portal of Summoning teleports heroes and no
// longer recruits from a selected external dwelling.
TEST_F(NewHorizonsPortalSummoningTest, PortalNoLongerSelectsOrRecruitsFromExternalDwellings)
{
	startGame();
	ASSERT_TRUE(newHorizonsMagic::rulesActive(gameState()->getMagicRules()));
	const auto sourceStock = source->creatures;
	const auto townRows = town->creatures;
	const auto resources = gameState()->getPlayerState(PLAYER)->resources;
	EXPECT_EQ(town->creatures.size(), town->getTown()->creatures.size()); // no legacy Portal row
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());

	EXPECT_FALSE(handler.selectPortalDwelling(town->id, source->id, PLAYER));
	EXPECT_EQ(town->portalSourceDwellingId, ObjectInstanceID::NONE);
	EXPECT_EQ(town->portalLastSelectionWeek, -1);

	// Even a link restored from an older save grants no remote recruitment.
	town->portalSourceDwellingId = source->id;
	town->portalLastSelectionWeek = 0;
	town->portalSelectionsThisWeek = 1;
	EXPECT_FALSE(handler.recruitCreatures(source->id, town->id, griffin, 1, 0, PLAYER, town->id));
	EXPECT_EQ(source->creatures, sourceStock);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, resources);
	for(const auto & slot : town->Slots())
		EXPECT_NE(slot.second->getCreatureID(), griffin);

	// The legacy weekly Portal stocking leaves Dungeon towns untouched.
	handler.setPortalDwelling(town, true, false);
	EXPECT_EQ(town->creatures, townRows);
}

TEST_F(NewHorizonsPortalSummoningTest, OlderSaveExtraPortalRowIsDroppedOnLoad)
{
	startGame();
	town->creatures.resize(town->getTown()->creatures.size() + 1);
	town->creatures.back() = {7, {griffin}};
	const auto townId = town->id;
	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	const auto * restoredTown = restored.getTown(townId);
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_EQ(restoredTown->creatures.size(), restoredTown->getTown()->creatures.size());
}

TEST_F(NewHorizonsPortalSummoningTest, RetiredPortalLinkAndWireContextStillRoundTripWithLegacyDefaultsAndLossGuards)
{
	startGame();
	// The retired link fields stay serialized so older saves load unchanged.
	town->portalSourceDwellingId = source->id;
	town->portalLastSelectionWeek = 0;
	town->portalSelectionsThisWeek = 1;
	town2->portalSourceDwellingId = source2->id;
	town2->portalLastSelectionWeek = 1;
	town2->portalSelectionsThisWeek = 1;

	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	ASSERT_NE(restored.getTown(town->id), nullptr);
	ASSERT_NE(restored.getTown(town2->id), nullptr);
	EXPECT_EQ(restored.getTown(town->id)->portalSourceDwellingId, source->id);
	EXPECT_EQ(restored.getTown(town->id)->portalLastSelectionWeek, 0);
	EXPECT_EQ(restored.getTown(town2->id)->portalSourceDwellingId, source2->id);
	EXPECT_EQ(restored.getTown(town2->id)->portalLastSelectionWeek, 1);

	SelectPortalDwelling selection;
	selection.townId = town->id;
	selection.sourceDwellingId = source->id;
	SetPortalDwellingSource update;
	update.townId = town->id;
	update.sourceDwellingId = source->id;
	update.lastSelectionWeek = 1;
	RecruitCreatures portalRequest(source->id, town->id, griffin, 2, 0, town->id);
	const auto roundTrip = [](auto & outgoing, auto & incoming)
	{
		CMemorySerializer wire;
		wire.oser.version = ESerializationVersion::CURRENT;
		wire.iser.version = ESerializationVersion::CURRENT;
		wire.oser & outgoing;
		wire.iser & incoming;
	};
	SelectPortalDwelling readSelection;
	SetPortalDwellingSource readUpdate;
	RecruitCreatures readRecruitment;
	roundTrip(selection, readSelection);
	roundTrip(update, readUpdate);
	roundTrip(portalRequest, readRecruitment);
	EXPECT_EQ(readSelection.townId, selection.townId);
	EXPECT_EQ(readSelection.sourceDwellingId, selection.sourceDwellingId);
	EXPECT_EQ(readUpdate.sourceDwellingId, update.sourceDwellingId);
	EXPECT_EQ(readUpdate.lastSelectionWeek, update.lastSelectionWeek);
	EXPECT_EQ(readRecruitment.tid, portalRequest.tid);
	EXPECT_EQ(readRecruitment.dst, portalRequest.dst);
	EXPECT_EQ(readRecruitment.portalTownId, town->id);

	const auto olderVersion = ESerializationVersion::NEW_HORIZONS_INVESTOR_INCOME;
	RecruitCreatures ordinaryRequest(source->id, hero->id, griffin, 1, 0);
	CMemorySerializer legacyRequestWire;
	legacyRequestWire.oser.version = olderVersion;
	legacyRequestWire.iser.version = olderVersion;
	legacyRequestWire.oser & ordinaryRequest;
	RecruitCreatures legacyRequestRead;
	legacyRequestWire.iser & legacyRequestRead;
	EXPECT_EQ(legacyRequestRead.portalTownId, ObjectInstanceID::NONE);

	CMemorySerializer rejectedRecruitment;
	rejectedRecruitment.oser.version = olderVersion;
	EXPECT_THROW(rejectedRecruitment.oser & portalRequest, std::runtime_error);
	EXPECT_TRUE(rejectedRecruitment.extractBuffer().empty());
	CMemorySerializer rejectedSelection;
	rejectedSelection.oser.version = olderVersion;
	EXPECT_THROW(rejectedSelection.oser & selection, std::runtime_error);
	EXPECT_TRUE(rejectedSelection.extractBuffer().empty());
	CMemorySerializer rejectedUpdate;
	rejectedUpdate.oser.version = olderVersion;
	EXPECT_THROW(rejectedUpdate.oser & update, std::runtime_error);
	EXPECT_TRUE(rejectedUpdate.extractBuffer().empty());

	// The historical shell carries the town identity and Portal fields. Modern
	// rewardable buildings have their own later format requirements.
	CGTownInstance historicalTown(gameState().get());
	historicalTown.ID = Obj::TOWN;
	historicalTown.subID = town->subID;
	historicalTown.tempOwner = PLAYER;
	CMemorySerializer legacyTownWire;
	legacyTownWire.oser.version = olderVersion;
	const uint32_t sentinel = 0x49504f52;
	legacyTownWire.oser & historicalTown;
	legacyTownWire.oser & sentinel;
	const auto legacyTownBytes = legacyTownWire.extractBuffer();
	CMemorySerializer legacyTownReader(legacyTownBytes);
	legacyTownReader.iser.version = olderVersion;
	legacyTownReader.iser.cb = gameState().get();
	CGTownInstance isolatedTown(gameState().get());
	isolatedTown.portalSourceDwellingId = source2->id;
	isolatedTown.portalLastSelectionWeek = 6;
	legacyTownReader.iser & isolatedTown;
	uint32_t restoredSentinel = 0;
	legacyTownReader.iser & restoredSentinel;
	EXPECT_EQ(restoredSentinel, sentinel);
	EXPECT_EQ(isolatedTown.portalSourceDwellingId, ObjectInstanceID::NONE);
	EXPECT_EQ(isolatedTown.portalLastSelectionWeek, -1);

	CMemorySerializer rejectedTownDownsave;
	rejectedTownDownsave.oser.version = olderVersion;
	EXPECT_THROW(rejectedTownDownsave.oser & *town, std::runtime_error);
	EXPECT_TRUE(rejectedTownDownsave.extractBuffer().empty());
}

TEST_F(NewHorizonsGovernedDwellingRecruitmentTest, GradeThreeTownAndLocalVisitsConsumeOneSharedStock)
{
	ASSERT_NO_FATAL_FAILURE(startDevelopedGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	town->clearSlots();
	const auto townRows = town->creatures;
	const auto originalResources = gameState()->getPlayerState(PLAYER)->resources;
	const auto townPrice = source->getTotalRecruitmentCost(griffin, 3, nullptr);
	ASSERT_TRUE(gameState()->getPlayerState(PLAYER)->estates.stewards.empty());
	ASSERT_TRUE(handler.recruitCreatures(source->id, town->id, griffin, 3, 0, PLAYER, town->id));
	EXPECT_EQ(source->creatures.front().first, 17u);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, originalResources - townPrice);
	const auto townSlot = town->getSlotFor(griffin);
	ASSERT_TRUE(townSlot.validSlot());
	EXPECT_EQ(town->getStackCount(townSlot), 3);
	hero->clearSlots();
	handler.queries->addQuery(std::make_shared<MapObjectVisitQuery>(&handler, source, hero));
	const auto localPrice = source->getTotalRecruitmentCost(griffin, 1, hero);
	ASSERT_TRUE(handler.recruitCreatures(source->id, hero->id, griffin, 1, 0, PLAYER));
	EXPECT_EQ(source->creatures.front().first, 16u);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, originalResources - townPrice - localPrice);
	EXPECT_EQ(town->creatures, townRows);
	EXPECT_EQ(town->portalSourceDwellingId, ObjectInstanceID::NONE);
}

TEST_F(NewHorizonsGovernedDwellingRecruitmentTest, DevelopmentRequiresTheExactClaimOwnerAndGradeWithoutChargingRejectedRequests)
{
	ASSERT_NO_FATAL_FAILURE(startDevelopedGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto originalStock = source->creatures;
	const auto originalResources = gameState()->getPlayerState(PLAYER)->resources;
	const auto unchanged = [&]
	{
		EXPECT_EQ(source->creatures, originalStock);
		EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, originalResources);
	};
	map()->storeGovernorDevelopment(source->id, 1);
	EXPECT_FALSE(townRecruitmentOffers::canRecruitAtGoverningTown(*source, *town));
	EXPECT_FALSE(handler.recruitCreatures(source->id, town->id, griffin, 1, 0, PLAYER, town->id));
	unchanged();
	map()->storeGovernorDevelopment(source->id, 2);
	EXPECT_FALSE(townRecruitmentOffers::canRecruitAtGoverningTown(*source, *town2));
	EXPECT_FALSE(handler.recruitCreatures(source->id, town2->id, griffin, 1, 0, PLAYER, town2->id));
	unchanged();
	source->tempOwner = OTHER_PLAYER;
	EXPECT_FALSE(townRecruitmentOffers::canRecruitAtGoverningTown(*source, *town));
	EXPECT_FALSE(handler.recruitCreatures(source->id, town->id, griffin, 1, 0, PLAYER, town->id));
	source->tempOwner = PLAYER;
	unchanged();
	EXPECT_FALSE(handler.recruitCreatures(source->id, town->id, griffin, 1, 0, PLAYER));
	unchanged();
}

TEST_F(NewHorizonsGovernedDwellingRecruitmentTest, DestinationIsTheGoverningTownOrItsRealVisitingAndGarrisonHeroes)
{
	ASSERT_NO_FATAL_FAILURE(startDevelopedGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto originalResources = gameState()->getPlayerState(PLAYER)->resources;
	EXPECT_FALSE(handler.recruitCreatures(source->id, remoteHero->id, griffin, 1, 0, PLAYER, town->id));
	EXPECT_EQ(source->creatures.front().first, 20u);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, originalResources);
	hero->clearSlots();
	remoteHero->clearSlots();
	town->setVisitingHero(hero);
	town->setGarrisonedHero(remoteHero);
	const auto visitingPrice = source->getTotalRecruitmentCost(griffin, 1, hero);
	ASSERT_TRUE(handler.recruitCreatures(source->id, hero->id, griffin, 1, 0, PLAYER, town->id));
	const auto garrisonPrice = source->getTotalRecruitmentCost(griffin, 1, remoteHero);
	ASSERT_TRUE(handler.recruitCreatures(source->id, remoteHero->id, griffin, 1, 0, PLAYER, town->id));
	EXPECT_EQ(source->creatures.front().first, 18u);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, originalResources - visitingPrice - garrisonPrice);
	const auto visitingSlot = hero->getSlotFor(griffin);
	const auto garrisonSlot = remoteHero->getSlotFor(griffin);
	ASSERT_TRUE(visitingSlot.validSlot() && garrisonSlot.validSlot());
	EXPECT_EQ(hero->getStackCount(visitingSlot), 1);
	EXPECT_EQ(remoteHero->getStackCount(garrisonSlot), 1);
}

TEST_F(NewHorizonsGovernedDwellingRecruitmentTest, PortalNoLongerAdmitsAnUndevelopedDwellingFromAnotherJurisdiction)
{
	ASSERT_NO_FATAL_FAILURE(startDevelopedGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	map()->storeGovernorDevelopment(source->id, 0);
	ASSERT_NE(map()->governorJurisdictionTown(source->visitablePos()), town2->id);
	ASSERT_FALSE(townRecruitmentOffers::canRecruitAtGoverningTown(*source, *town2));
	EXPECT_FALSE(handler.selectPortalDwelling(town2->id, source->id, PLAYER));
	EXPECT_FALSE(handler.recruitCreatures(source->id, town2->id, griffin, 1, 0, PLAYER, town2->id));
	EXPECT_EQ(source->creatures.front().first, 20u);
}

TEST_F(NewHorizonsGovernedDwellingRecruitmentTest, OrdinaryPriceAndEmptyStockChecksRemainAtomic)
{
	ASSERT_NO_FATAL_FAILURE(startDevelopedGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto price = source->getTotalRecruitmentCost(griffin, 1, nullptr);
	ASSERT_GT(price[EGameResID::GOLD], 0);
	auto * player = gameState()->getPlayerState(PLAYER);
	player->resources = price;
	--player->resources[EGameResID::GOLD];
	const auto insufficient = player->resources;
	const auto stock = source->creatures;
	EXPECT_FALSE(handler.recruitCreatures(source->id, town->id, griffin, 1, 0, PLAYER, town->id));
	EXPECT_EQ(player->resources, insufficient);
	EXPECT_EQ(source->creatures, stock);
	player->resources = price;
	source->creatures.front().first = 0;
	EXPECT_TRUE(townRecruitmentOffers::canRecruitAtGoverningTown(*source, *town));
	EXPECT_FALSE(handler.recruitCreatures(source->id, town->id, griffin, 1, 0, PLAYER, town->id));
	EXPECT_EQ(player->resources, price);
	EXPECT_EQ(source->creatures.front().first, 0u);
}
