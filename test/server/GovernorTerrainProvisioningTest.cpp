/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/artifact/CartStores.h"
#include "../../lib/entities/hero/NewHorizonsHoardedPower.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorFoundry.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
#include "../../lib/networkPacks/CartStoresPacks.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
using namespace newHorizonsGovernors;
namespace stores = newHorizonsCartStores;

constexpr PlayerColor supplyOwner(0);
constexpr PlayerColor supplyOpponent(1);
const int3 supplyTownPosition{10, 10, 0};
const int3 supplyGovernorPosition{24, 24, 0};
const int3 supplyRecipientPosition{24, 27, 0};
const int3 supplyConquerorPosition{28, 29, 0};

class GovernorTerrainProvisioningTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
	CGHeroInstance * recipient = nullptr;
	CGHeroInstance * conqueror = nullptr;
	bool provisioning = true;

	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
		JsonNode rules;
		rules["projectTrackVersion"].Integer() = 2;
		rules["baseWork"].Integer() = 1000;
		// A scenario with zero days of interregnum makes a same-week capture possible.
		rules["interregnumDays"].Integer() = 0;
		if(provisioning)
			rules["terrainProvisioningVersion"].Integer() = 1;
		else
			loaded->overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}

	void startGame()
	{
		const CreatureID troops(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(supplyOwner).playerActive(supplyOpponent)
			.town(supplyTownPosition, FactionID::TOWER, supplyOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, supplyOpponent).townGarrison({})
			.hero(supplyGovernorPosition, HeroTypeID(HeroTypeID::decode("core:solmyr")), supplyOwner)
				.heroExperience(0).heroGarrison({{troops, 1}})
			.hero(supplyRecipientPosition, HeroTypeID(HeroTypeID::decode("core:nagash")), supplyOwner)
				.heroExperience(0).heroGarrison({{troops, 1}})
			.hero(supplyConquerorPosition, HeroTypeID(HeroTypeID::decode("core:orrin")), supplyOpponent)
				.heroExperience(0).heroGarrison({{troops, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>(supplyTownPosition);
		governor = findHeroAt(supplyGovernorPosition);
		recipient = findHeroAt(supplyRecipientPosition);
		conqueror = findHeroAt(supplyConquerorPosition);
		ASSERT_TRUE(town && governor && recipient && conqueror);
		ASSERT_EQ(terrainProvisioningEnabled(*town->cb), provisioning);
	}

	void appoint(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(supplyOwner);
		handler.turnOrder->addPlayer(supplyOpponent);
		handler.turnOrder->onGameStarted();
		putVisitor(handler, *governor);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, supplyOwner));
	}

	void putVisitor(CGameHandler & handler, CGHeroInstance & hero)
	{
		handler.changeObjPos(hero.id, town->visitablePos(), hero.getOwner());
		town->setVisitingHero(&hero);
	}

	std::vector<int3> openClaimTiles() const
	{
		std::vector<int3> result;
		for(const auto & position : map()->governorJurisdictionTiles(town->id))
			if(isFertileGovernorTile(*town, position))
				result.push_back(position);
		return result;
	}

	void paint(const std::vector<int3> & positions, size_t first, size_t end, TerrainId terrain)
	{
		for(size_t index = first; index < end; ++index)
			map()->getTile(positions.at(index)).terrainType = terrain;
	}

	void setCartStores(CGameHandler & handler, const CGHeroInstance & hero, int amount)
	{
		const auto * cart = stores::equippedCart(&hero);
		ASSERT_NE(cart, nullptr);
		SetCartStores pack;
		pack.hero = hero.id;
		pack.artifact = cart->getId();
		pack.stores = static_cast<int8_t>(amount);
		handler.sendAndApply(pack);
	}

	void equipCart(CGameHandler & handler, const CGHeroInstance & hero, int amount)
	{
		if(hero.getArt(ArtifactPosition::MACH2))
			handler.removeArtifact(ArtifactLocation(hero.id, ArtifactPosition::MACH2));
		ASSERT_TRUE(handler.giveHeroNewArtifact(&hero, ArtifactID::AMMO_CART, ArtifactPosition::MACH2));
		ASSERT_NO_FATAL_FAILURE(setCartStores(handler, hero, amount));
	}
};
}

TEST_F(GovernorTerrainProvisioningTest, CisternsFillOnlyPortableBufferAndKeepItWhenLeavingAndReloading)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), supplyOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));

	const auto tiles = openClaimTiles();
	ASSERT_GE(tiles.size(), 13u);
	paint(tiles, 0, 5, ETerrainId::SAND);
	EXPECT_FALSE(projectQuote(*town, ProjectType::CISTERNS, town->id));
	map()->storeGovernorProjectRank(ProjectType::CISTERNS, town->id, 5);
	town->setVisitingHero(nullptr);
	handler.changeObjPos(governor->id, tiles.front(), supplyOwner);
	EXPECT_EQ(terrainEligibleTiles(*town, ProjectType::CISTERNS), 5);
	EXPECT_EQ(effectiveTerrainProjectStep(*town, ProjectType::CISTERNS, 5), 0);
	EXPECT_EQ(cisternBufferCapacity(*town, 5), 0);

	handler.onNewTurn();
	EXPECT_EQ(governor->getBufferSpellPoints(), 0);
	paint(tiles, 5, 13, ETerrainId::SAND);
	map()->getTile(tiles[12]).roadType = RoadId::DIRT_ROAD;
	EXPECT_EQ(terrainEligibleTiles(*town, ProjectType::CISTERNS), 12);
	EXPECT_EQ(effectiveTerrainProjectStep(*town, ProjectType::CISTERNS, 1), 1);
	EXPECT_EQ(effectiveTerrainProjectStep(*town, ProjectType::CISTERNS, 5), 2);
	EXPECT_EQ(cisternBufferCapacity(*town, 5), 4);
	EXPECT_EQ(cisternManaRecovery(*governor), 0);
	governor->setNormalSpellPoints(0);
	const auto normalAfterDawn = newHorizonsHeroes::dailySpellPointRecovery(*governor, true).normal;

	handler.onNewTurn();
	EXPECT_EQ(governor->getNormalSpellPoints(), normalAfterDawn);
	EXPECT_EQ(governor->getBufferSpellPoints(), 4);
	ASSERT_TRUE(governor->grantBufferSpellPoints(3));
	handler.onNewTurn();
	EXPECT_EQ(governor->getBufferSpellPoints(), 7);

	map()->getTile(supplyGovernorPosition).terrainType = ETerrainId::SAND;
	ASSERT_NE(map()->governorJurisdictionTown(supplyGovernorPosition), town->id);
	handler.changeObjPos(governor->id, supplyGovernorPosition, supplyOwner);
	ASSERT_TRUE(governor->removeBufferSpellPoints(1));
	handler.onNewTurn();
	EXPECT_EQ(governor->getBufferSpellPoints(), 6);

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * restoredTown = restored->getTown(town->id);
	const auto * restoredGovernor = restored->getHero(governor->id);
	ASSERT_TRUE(restoredTown && restoredGovernor);
	EXPECT_TRUE(terrainProvisioningEnabled(*restoredTown->cb));
	EXPECT_EQ(currentLevel(*restoredTown, ProjectType::CISTERNS), 5);
	EXPECT_EQ(cisternBufferCapacity(*restoredTown, 5), 4);
	EXPECT_EQ(restoredGovernor->getBufferSpellPoints(), 6);
	EXPECT_EQ(restoredGovernor->visitablePos(), supplyGovernorPosition);
}

TEST_F(GovernorTerrainProvisioningTest, CisternsRespectTheLowerHoardedPowerCap)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), supplyOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto tiles = openClaimTiles();
	ASSERT_GE(tiles.size(), 18u);
	paint(tiles, 0, 18, ETerrainId::SAND);
	map()->storeGovernorProjectRank(ProjectType::CISTERNS, town->id, 5);

	handler.changeObjPos(recipient->id, tiles.front(), supplyOwner);
	handler.changePrimSkill(recipient, PrimarySkill::KNOWLEDGE, 20, ChangeValueMode::ABSOLUTE);
	recipient->setNormalSpellPoints(0);
	const auto cap = newHorizonsHeroes::hoardedPowerCap(*recipient);
	ASSERT_TRUE(cap);
	ASSERT_GT(*cap, 0);
	ASSERT_LT(*cap, cisternBufferCapacity(*town, 5));
	ASSERT_EQ(newHorizonsHeroes::dailySpellPointRecovery(*recipient, true).bufferGain, 0);

	handler.onNewTurn();
	EXPECT_EQ(recipient->getBufferSpellPoints(), *cap);
	EXPECT_EQ(governor->getBufferSpellPoints(), 0);
}

TEST_F(GovernorTerrainProvisioningTest, CapturedLegacyCisternsContinueRestoringOnlyNormalPoints)
{
	provisioning = false;
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), supplyOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto tiles = openClaimTiles();
	ASSERT_FALSE(tiles.empty());
	map()->getTile(tiles.front()).terrainType = ETerrainId::SAND;
	town->setVisitingHero(nullptr);
	handler.changeObjPos(governor->id, tiles.front(), supplyOwner);
	governor->setNormalSpellPoints(0);
	const auto ordinary = newHorizonsHeroes::dailySpellPointRecovery(*governor, true).normal;
	map()->storeGovernorProjectRank(ProjectType::CISTERNS, town->id, 5);
	EXPECT_EQ(cisternManaRecovery(*governor), 10);

	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(supplyOwner), 1000);

	constexpr auto oldVersion = ESerializationVersion::NEW_HORIZONS_FIRST_TAVERN_HIRE;
	CMemorySerializer oldCapture;
	oldCapture.oser.version = oldVersion;
	ASSERT_NO_THROW(oldCapture.oser & *gameState());
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	ASSERT_NO_THROW(restored->loadReplaySnapshot(ReplayPayload(oldCapture.extractBuffer(), oldVersion)));
	const auto * restoredGovernor = restored->getHero(governor->id);
	ASSERT_NE(restoredGovernor, nullptr);
	EXPECT_EQ(restored->getHeroRecruitmentGoldCost(supplyOwner), 1000);
	EXPECT_FALSE(terrainProvisioningEnabled(*restoredGovernor->cb));
	EXPECT_EQ(cisternManaRecovery(*restoredGovernor), 10);

	GameHandlerTestServer restoredServer(restored, supplyOwner);
	CGameHandler restoredHandler(restoredServer, restored);
	restoredHandler.onNewTurn();
	EXPECT_EQ(restoredGovernor->getNormalSpellPoints(), std::min(restoredGovernor->manaLimit(), ordinary + 10));
	EXPECT_EQ(restoredGovernor->getBufferSpellPoints(), 0);
}

TEST_F(GovernorTerrainProvisioningTest, FoundryRequiresSixOpenClaimedLavaTilesAndCompletesWithOrdinaryWork)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), supplyOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto tiles = openClaimTiles();
	ASSERT_GE(tiles.size(), 7u);
	paint(tiles, 0, 6, ETerrainId::LAVA);
	map()->getTile(tiles[5]).roadType = RoadId::DIRT_ROAD;
	EXPECT_EQ(terrainEligibleTiles(*town, ProjectType::FOUNDRY), 5);
	EXPECT_FALSE(projectQuote(*town, ProjectType::FOUNDRY, town->id));

	paint(tiles, 6, 7, ETerrainId::LAVA);
	EXPECT_EQ(terrainEligibleTiles(*town, ProjectType::FOUNDRY), 6);
	const auto quote = projectQuote(*town, ProjectType::FOUNDRY, town->id);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->targetLevel, 1);
	EXPECT_EQ(quote->cartStoresPerWeekIncrease, 1);
	ASSERT_EQ(effectiveTerrainProjectStep(*town, ProjectType::FOUNDRY, quote->targetLevel), 1);
	handler.giveResources(supplyOwner, quote->cost);
	ASSERT_NO_FATAL_FAILURE(equipCart(handler, *governor, 0));
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::FOUNDRY, town->id, SpellID::NONE, supplyOwner));
	handler.onNewTurn();
	EXPECT_EQ(currentLevel(*town, ProjectType::FOUNDRY), 1);
	EXPECT_EQ(stores::cartStores(governor), 0);
	EXPECT_EQ(foundryStoresRemaining(*town), 1);
	handler.onNewTurn();
	EXPECT_EQ(stores::cartStores(governor), 1);
	EXPECT_EQ(foundryStoresRemaining(*town), 0);
}

TEST_F(GovernorTerrainProvisioningTest, FoundrySharesWeeklySupplyAndPreservesSpentStoresThroughSaveAndCapture)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), supplyOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto tiles = openClaimTiles();
	ASSERT_GE(tiles.size(), 12u);
	paint(tiles, 0, 12, ETerrainId::LAVA);
	map()->storeGovernorProjectRank(ProjectType::FOUNDRY, town->id, 3);
	ASSERT_EQ(effectiveTerrainProjectStep(*town, ProjectType::FOUNDRY, 3), 2);

	const int governorCap = stores::maxCartStores(governor);
	ASSERT_NO_FATAL_FAILURE(equipCart(handler, *governor, governorCap - 1));
	ASSERT_NO_FATAL_FAILURE(equipCart(handler, *recipient, 0));
	ASSERT_NO_FATAL_FAILURE(equipCart(handler, *conqueror, 0));
	handler.onNewTurn();
	EXPECT_EQ(stores::cartStores(governor), governorCap);
	EXPECT_EQ(stores::cartStores(recipient), 0);
	EXPECT_EQ(stores::cartStores(conqueror), 0);

	const auto firstWeek = foundryWeek(gameState()->getCalendar());
	EXPECT_EQ(map()->governorFoundryStoresUsed(town->id, firstWeek), 1);
	ASSERT_NO_FATAL_FAILURE(setCartStores(handler, *governor, governorCap - 1));
	SetCartStores duplicate;
	duplicate.hero = governor->id;
	duplicate.artifact = stores::equippedCart(governor)->getId();
	duplicate.stores = static_cast<int8_t>(governorCap);
	duplicate.foundryTown = town->id;
	duplicate.foundryWeek = firstWeek;
	duplicate.foundrySpentBefore = 0;
	EXPECT_THROW(gameState()->apply(duplicate), std::runtime_error);
	EXPECT_EQ(stores::cartStores(governor), governorCap - 1);
	EXPECT_EQ(map()->governorFoundryStoresUsed(town->id, firstWeek), 1);
	ASSERT_NO_FATAL_FAILURE(setCartStores(handler, *governor, governorCap));

	handler.changeObjPos(recipient->id, town->visitablePos(), supplyOwner);
	town->setGarrisonedHero(recipient);
	handler.onNewTurn();
	EXPECT_EQ(stores::cartStores(governor), governorCap);
	EXPECT_EQ(stores::cartStores(recipient), 1);
	EXPECT_EQ(map()->governorFoundryStoresUsed(town->id, firstWeek), 2);
	ASSERT_NO_FATAL_FAILURE(setCartStores(handler, *governor, 0));

	constexpr auto oldVersion = ESerializationVersion::NEW_HORIZONS_TOWN_SPECIALIZATIONS;
	CMemorySerializer downsaveWorld;
	downsaveWorld.oser.version = oldVersion;
	EXPECT_THROW(downsaveWorld.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(downsaveWorld.extractBuffer().empty());

	LobbyStartGame lobby;
	lobby.initializedGameState = gameState();
	CMemorySerializer downsaveLobby;
	downsaveLobby.oser.version = oldVersion;
	EXPECT_THROW(downsaveLobby.oser & lobby, std::runtime_error);
	EXPECT_TRUE(downsaveLobby.extractBuffer().empty());

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * restoredGovernor = restored->getHero(governor->id);
	const auto * restoredRecipient = restored->getHero(recipient->id);
	ASSERT_TRUE(restoredGovernor && restoredRecipient);
	EXPECT_EQ(restored->getMap().governorFoundryStoresUsed(town->id, firstWeek), 2);
	GameHandlerTestServer restoredServer(restored, supplyOwner);
	CGameHandler restoredHandler(restoredServer, restored);
	restoredHandler.onNewTurn();
	EXPECT_EQ(stores::cartStores(restoredGovernor), 0);
	EXPECT_EQ(stores::cartStores(restoredRecipient), 1);

	town->setVisitingHero(nullptr);
	town->setGarrisonedHero(nullptr);
	handler.changeObjPos(governor->id, supplyGovernorPosition, supplyOwner);
	handler.changeObjPos(recipient->id, supplyRecipientPosition, supplyOwner);
	handler.setOwner(town, supplyOpponent);
	ASSERT_EQ(currentLevel(*town, ProjectType::FOUNDRY), 3);
	EXPECT_EQ(map()->governorFoundryStoresUsed(town->id, firstWeek), 2);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	if(!handler.turnOrder->isPlayerMakingTurn(supplyOpponent))
		ASSERT_TRUE(handler.turnOrder->onPlayerEndsTurn(supplyOwner));
	ASSERT_TRUE(handler.turnOrder->isPlayerMakingTurn(supplyOpponent));
	putVisitor(handler, *conqueror);
	ASSERT_TRUE(handler.assignTownSteward(town->id, conqueror->id, supplyOpponent));

	handler.onNewTurn();
	EXPECT_EQ(stores::cartStores(conqueror), 0);
	const auto week = gameState()->getCalendar().getDaysInWeek();
	while(gameState()->day < week)
		handler.onNewTurn();
	EXPECT_EQ(stores::cartStores(conqueror), 0);
	handler.onNewTurn();
	EXPECT_GT(stores::cartStores(conqueror), 0);
	EXPECT_LE(stores::cartStores(conqueror), 2);
}

TEST_F(GovernorTerrainProvisioningTest, FoundryRejectsFutureWeekReceiptsBeforeWorldWrite)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), supplyOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::FOUNDRY, town->id, 1);
	const auto futureWeek = foundryWeek(gameState()->getCalendar()) + 1;
	map()->spendGovernorFoundryStores(town->id, futureWeek, 1);
	ASSERT_EQ(map()->governorFoundryStoresUsed(town->id, futureWeek), 1);

	CMemorySerializer snapshot;
	snapshot.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES;
	EXPECT_THROW(snapshot.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(snapshot.extractBuffer().empty());
}
