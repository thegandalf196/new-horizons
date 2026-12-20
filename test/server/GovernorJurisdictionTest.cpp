/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../ReleasedEstatesCaptures.h"
#include "../mock/GameHandlerTestServer.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../client/adventureMap/GovernorReminderPaths.h"
#include "../../lib/pathfinder/PathfinderCache.h"

namespace
{
const PlayerColor jurisdictionOwner(0);
const PlayerColor jurisdictionOpponent(1);

class GovernorJurisdictionTest : public TinyMapGameTest
{
protected:
	bool enabled = true;
	CGTownInstance * first = nullptr;
	CGTownInstance * second = nullptr;
	Services * gameServices() override { return LIBRARY; }

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(enabled));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
		JsonNode rules;
		rules["maximumExpansions"].Integer() = 3;
		for(int index = 0; index < 4; ++index)
			rules["initialRadii"].Vector().emplace_back(static_cast<int64_t>(5));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
		if(!enabled) // Written at an older format.
			testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded);
	}

	void startGame(bool withFieldHero = false)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(jurisdictionOwner).playerActive(jurisdictionOpponent)
			.town({8, 10, 0}, FactionID::CASTLE, jurisdictionOpponent).townGarrison({})
			.town({12, 10, 0}, FactionID::TOWER, jurisdictionOwner).townGarrison({});
		if(withFieldHero)
			builder.hero({30, 10, 0}, HeroTypeID(0), jurisdictionOwner).heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(builder));
		first = expectAt<CGTownInstance>({8, 10, 0});
		second = expectAt<CGTownInstance>({12, 10, 0});
		ASSERT_NE(first, nullptr);
		ASSERT_NE(second, nullptr);
		ASSERT_LT(first->id, second->id);
	}
};

class DisabledGovernorJurisdictionTest : public GovernorJurisdictionTest
{
protected:
	DisabledGovernorJurisdictionTest() { enabled = false; }
};
}

TEST_F(GovernorJurisdictionTest, ReservesAllEntrancesThenAllocatesOverlapsByStableTownIdentity)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto a = first->visitablePos();
	const auto b = second->visitablePos();
	EXPECT_EQ(map()->governorJurisdictionTown(a), first->id);
	EXPECT_EQ(map()->governorJurisdictionTown(b), second->id);
	const auto overlap = a + int3(2, 0, 0);
	EXPECT_EQ(map()->governorJurisdictionTown(overlap), first->id);
	EXPECT_NE(first->getOwner(), second->getOwner());
	EXPECT_EQ(map()->governorJurisdictionTown(a + int3(-4, -4, 0)), ObjectInstanceID::NONE);
	EXPECT_EQ(map()->governorJurisdictionTown(int3(a.x, a.y, 1)), ObjectInstanceID::NONE);
	EXPECT_EQ(map()->governorJurisdictionTown(int3(-1, a.y, 0)), ObjectInstanceID::NONE);
}

TEST_F(GovernorJurisdictionTest, FieldHeroMustBeAbleToReachClaimBeforeTheNextDawn)
{
	ASSERT_NO_FATAL_FAILURE(startGame(true));
	auto * hero = expectAt<CGHeroInstance>({30, 10, 0});
	ASSERT_NE(hero, nullptr);
	revealMap(jurisdictionOwner);
	auto callback = makeCallback(jurisdictionOwner);
	const auto tiles = callback->getGovernorJurisdictionTiles(second->id);
	ASSERT_FALSE(tiles.empty());
	ASSERT_FALSE(vstd::contains(tiles, hero->visitablePos()));
	PathfinderCache cache(callback.get(), PathfinderOptions(*callback));
	const auto canReturn = [&](int movement)
	{
		hero->setMovementPoints(movement);
		cache.invalidatePaths();
		const auto paths = cache.getPathsInfo(hero);
		return std::ranges::any_of(tiles, [&](const int3 & tile) { return stewardReminder::canEnterToday(*paths, tile); });
	};
	EXPECT_FALSE(canReturn(0));
	EXPECT_FALSE(canReturn(1));
	EXPECT_TRUE(canReturn(3000));
}

TEST(GovernorJurisdictionReminder, RequiresArrivalRatherThanInteractionOrTransit)
{
	CGPathNode node;
	node.turns = 0;
	node.layer = EPathfindingLayer::LAND;
	node.accessible = EPathAccessibility::ACCESSIBLE;
	node.action = EPathNodeAction::NORMAL;
	EXPECT_TRUE(stewardReminder::canEnterToday(node));
	node.action = EPathNodeAction::BLOCKING_VISIT;
	EXPECT_FALSE(stewardReminder::canEnterToday(node));
	node.action = EPathNodeAction::TELEPORT_BLOCKING_VISIT;
	EXPECT_FALSE(stewardReminder::canEnterToday(node));
	node.action = EPathNodeAction::NORMAL;
	node.layer = EPathfindingLayer::AIR;
	EXPECT_FALSE(stewardReminder::canEnterToday(node));
	node.layer = EPathfindingLayer::SAIL;
	EXPECT_TRUE(stewardReminder::canEnterToday(node));
	node.turns = 1;
	EXPECT_FALSE(stewardReminder::canEnterToday(node));
}

TEST_F(GovernorJurisdictionTest, CaptureAndLateCastleDoNotRebuildClaimsOrRestoreExpansionCapacity)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_TRUE(map()->expandGovernorJurisdiction(first->id));
	const auto aClaims = map()->governorJurisdictionTiles(first->id);
	const auto bClaims = map()->governorJurisdictionTiles(second->id);
	GameHandlerTestServer server(gameState(), jurisdictionOwner);
	CGameHandler handler(server, gameState());
	handler.setOwner(first, jurisdictionOwner);
	first->addBuilding(BuildingID::CASTLE);
	map()->initializeGovernorJurisdiction();
	EXPECT_EQ(map()->governorJurisdictionTiles(first->id), aClaims);
	EXPECT_EQ(map()->governorJurisdictionTiles(second->id), bClaims);
	EXPECT_EQ(map()->governorJurisdictionExpansion(first->id), 1);
}

TEST_F(GovernorJurisdictionTest, ExpansionAddsOneRingWithoutDisplacingClaimsAndStopsAtCapturedCap)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto bClaims = map()->governorJurisdictionTiles(second->id);
	const auto probe = first->visitablePos() + int3(0, -6, 0);
	EXPECT_EQ(map()->governorJurisdictionTown(probe), ObjectInstanceID::NONE);
	EXPECT_TRUE(map()->canGovernorJurisdictionClaimNext(first->id, probe));
	EXPECT_FALSE(map()->canGovernorJurisdictionClaimNext(first->id, second->visitablePos()));
	EXPECT_FALSE(map()->canGovernorJurisdictionClaimNext(first->id, probe + int3(0, -1, 0)));
	for(int level = 1; level <= 3; ++level)
	{
		ASSERT_TRUE(map()->expandGovernorJurisdiction(first->id));
		EXPECT_EQ(map()->governorJurisdictionExpansion(first->id), level);
		EXPECT_EQ(map()->governorJurisdictionTiles(second->id), bClaims);
	}
	EXPECT_EQ(map()->governorJurisdictionTown(probe), first->id);
	EXPECT_FALSE(map()->canExpandGovernorJurisdiction(first->id));
	const auto claims = map()->governorJurisdictionTiles(first->id);
	EXPECT_FALSE(map()->expandGovernorJurisdiction(first->id));
	EXPECT_EQ(map()->governorJurisdictionTiles(first->id), claims);
}

TEST_F(GovernorJurisdictionTest, SnapshotPreservesActualClaimsAndRejects1182BeforeWriting)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_TRUE(map()->expandGovernorJurisdiction(second->id));
	CMemorySerializer wire;
	wire.iser.cb = gameState().get();
	wire.oser & *map();
	CMap restored(gameState().get());
	wire.iser & restored;
	EXPECT_EQ(restored.governorJurisdictionTiles(first->id), map()->governorJurisdictionTiles(first->id));
	EXPECT_EQ(restored.governorJurisdictionTiles(second->id), map()->governorJurisdictionTiles(second->id));
	EXPECT_EQ(restored.governorJurisdictionExpansion(second->id), 1);
	CMemorySerializer oldMap;
	oldMap.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	EXPECT_THROW(oldMap.oser & *map(), std::runtime_error);
	EXPECT_TRUE(oldMap.extractBuffer().empty());
	CMemorySerializer oldWorld;
	oldWorld.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	EXPECT_THROW(oldWorld.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(oldWorld.extractBuffer().empty());
}

TEST_F(GovernorJurisdictionTest, CallbackNeverRevealsEnemyAdministrationOrUnseenOwnClaims)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	auto callback = makeCallback(jurisdictionOwner);
	revealMap(jurisdictionOwner);
	EXPECT_EQ(callback->getGovernorJurisdictionTown(first->visitablePos()), ObjectInstanceID::NONE);
	EXPECT_TRUE(callback->getGovernorJurisdictionTiles(first->id).empty());
	EXPECT_EQ(callback->getGovernorJurisdictionExpansion(first->id), -1);
	EXPECT_EQ(callback->getGovernorJurisdictionObject(second->id), second->id);
	EXPECT_FALSE(callback->getGovernorJurisdictionTiles(second->id).empty());
	setMapVisibility(jurisdictionOwner, false);
	EXPECT_EQ(callback->getGovernorJurisdictionTown(second->visitablePos()), ObjectInstanceID::NONE);
	EXPECT_TRUE(callback->getGovernorJurisdictionTiles(second->id).empty());
}

TEST_F(DisabledGovernorJurisdictionTest, Legacy1182ReadKeepsGovernorsDisabledDespiteInstalledDefaults)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	EXPECT_EQ(map()->governorJurisdictionExpansion(first->id), -1);
	EXPECT_FALSE(map()->expandGovernorJurisdiction(first->id));
	map()->overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
	CMemorySerializer wire;
	wire.oser.version = wire.iser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	wire.iser.cb = gameState().get();
	wire.oser & *map();
	CMap restored(gameState().get());
	wire.iser & restored;
	EXPECT_FALSE(restored.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS));
	EXPECT_FALSE(restored.getSettings().getBoolean(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES));
	EXPECT_TRUE(restored.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES).Struct().empty());
	EXPECT_EQ(restored.governorJurisdictionExpansion(first->id), -1);
}

TEST(GovernorRulesAdmission, SavedAbsenceAndMalformedNumbersDoNotInheritNewRules)
{
	GameSettings settings;
	JsonNode installed;
	installed["towns"]["governors"].Bool() = true;
	installed["towns"]["governorRules"]["interregnumDays"].Integer() = 7;
	settings.loadBase(installed);
	CMemorySerializer wire;
	wire.oser.version = wire.iser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	GameSettings original;
	wire.oser & original;
	wire.iser & settings;
	EXPECT_FALSE(settings.getBoolean(EGameSettings::TOWNS_GOVERNORS));
	EXPECT_TRUE(settings.getValue(EGameSettings::TOWNS_GOVERNOR_RULES).Struct().empty());
	JsonNode invalid;
	invalid["towns"]["governorRules"]["interregnumDays"].Integer() = -1;
	EXPECT_THROW(settings.loadOverrides(invalid), std::runtime_error);
	invalid["towns"]["governorRules"]["interregnumDays"].Float() = 7.5;
	EXPECT_THROW(settings.loadOverrides(invalid), std::runtime_error);
}
