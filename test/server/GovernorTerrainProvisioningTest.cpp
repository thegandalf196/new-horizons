/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "../ReleasedEstatesCaptures.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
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
		{
			loaded->overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
			testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded); // Written at an older format.
		}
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

TEST_F(GovernorTerrainProvisioningTest, RetiredFoundryIsNotOfferedAndSavedRanksStayInert)
{
	// Ammo Cart Stores were removed, and the Foundry with them: no quote on six claimed
	// Lava tiles, and an older save's rank and weekly receipt load, survive dawn and save again.
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), supplyOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto tiles = openClaimTiles();
	ASSERT_GE(tiles.size(), 12u);
	paint(tiles, 0, 12, ETerrainId::LAVA);
	EXPECT_FALSE(projectQuote(*town, ProjectType::FOUNDRY, town->id));
	ASSERT_TRUE(handler.giveHeroNewArtifact(governor, ArtifactID::AMMO_CART, ArtifactPosition::MACH2));
	ResourceSet funds;
	funds[GameResID::GOLD] = 20000;
	funds[GameResID::WOOD] = 20;
	funds[GameResID::ORE] = 20;
	handler.giveResources(supplyOwner, funds);
	EXPECT_FALSE(handler.commissionGovernorProject(town->id, ProjectType::FOUNDRY, town->id, SpellID::NONE, supplyOwner));

	map()->storeGovernorProjectRank(ProjectType::FOUNDRY, town->id, 3);
	const auto firstWeek = foundryWeek(gameState()->getCalendar());
	map()->spendGovernorFoundryStores(town->id, firstWeek, 1);
	handler.onNewTurn();
	EXPECT_EQ(currentLevel(*town, ProjectType::FOUNDRY), 3);
	EXPECT_EQ(map()->governorFoundryStoresUsed(town->id, firstWeek), 1);
	EXPECT_FALSE(projectQuote(*town, ProjectType::FOUNDRY, town->id));

	// The retired Stores packet still deserializes and changes nothing.
	SetCartStores legacy;
	legacy.hero = governor->id;
	legacy.artifact = governor->getArt(ArtifactPosition::MACH2)->getId();
	legacy.stores = 0;
	EXPECT_NO_THROW(gameState()->apply(legacy));
	EXPECT_EQ(map()->governorFoundryStoresUsed(town->id, firstWeek), 1);

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * restoredTown = restored->getTown(town->id);
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_EQ(currentLevel(*restoredTown, ProjectType::FOUNDRY), 3);
	EXPECT_EQ(restored->getMap().governorFoundryStoresUsed(town->id, firstWeek), 1);
	EXPECT_FALSE(projectQuote(*restoredTown, ProjectType::FOUNDRY, town->id));
	EXPECT_NE(restored->getHero(governor->id)->getArt(ArtifactPosition::MACH2), nullptr);

	constexpr auto oldVersion = ESerializationVersion::NEW_HORIZONS_TOWN_SPECIALIZATIONS;
	CMemorySerializer downsaveWorld;
	downsaveWorld.oser.version = oldVersion;
	EXPECT_THROW(downsaveWorld.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(downsaveWorld.extractBuffer().empty());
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
