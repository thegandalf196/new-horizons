/*
 * TinyH3MBuilderTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "../OriginalDataRequirement.h"

#include "../mock/TinyH3MBuilder.h"
#include "../mock/mock_MapServiceTinyH3M.h"
#include "../mock/mock_Services.h"

#include "../../lib/StartInfo.h"
#include "../../lib/VCMIDirs.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/callback/EditorCallback.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/filesystem/CMemoryBuffer.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGPandoraBox.h"
#include "../../lib/mapObjects/CGResource.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/ObjectTemplate.h"
#include "../../lib/mapObjects/TownBuildingInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include "../../lib/mapObjects/Quest.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapping/CCastleEvent.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/mapping/MapFormat.h"
#include "../../lib/mapping/MapFormatH3M.h"
#include "../../lib/mapping/MapFormatJson.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/JsonDeserializer.h"
#include "../../lib/serializer/JsonSerializer.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <zlib.h>

namespace
{
auto loadHeader(std::vector<uint8_t> bytes)
{
	CMemoryBuffer buf;
	buf.write(bytes.data(), static_cast<si64>(bytes.size()));
	buf.seek(0);

	// modName "core" so readLocalizedString -> mapRegisterLocalizedString can resolve mod language
	CMapLoaderH3M loader("TinyH3MBuilderTest", "core", "ASCII", &buf);
	return loader.loadMapHeader();
}

// Returned aggregate keeps the backing buffer and EditorCallback alive for the lifetime of the CMap.
struct LoadedMap
{
	std::unique_ptr<CMap>           map;
	std::unique_ptr<CMemoryBuffer>  stream;
	std::unique_ptr<EditorCallback> cb;
};

LoadedMap loadMap(std::vector<uint8_t> bytes)
{
	LoadedMap r;
	r.stream = std::make_unique<CMemoryBuffer>();
	r.stream->write(bytes.data(), static_cast<si64>(bytes.size()));
	r.stream->seek(0);
	// Same callback the mapeditor uses — provides the non-null IGameInfoCallback that
	// per-type object handlers (Keymaster / Border Guard / ...) assert on in their factory.
	r.cb = std::make_unique<EditorCallback>(nullptr);

	CMapLoaderH3M loader("TinyH3MBuilderTest", "core", "ASCII", r.stream.get());
	r.map = loader.loadMap(r.cb.get());
	r.cb->setMap(r.map.get());
	return r;
}
}

TEST(TinyH3MBuilderTest, TwoLevelMapHasTwoLayers)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::ROE)
		.size(36, /*twoLevel*/ true)
		.name("TwoLevelROE")
		.buildAndDump("TwoLevelMapHasTwoLayers");

	auto header = loadHeader(std::move(bytes));
	ASSERT_NE(header, nullptr);
	EXPECT_EQ(header->mapLayers.size(), 2u);
}

TEST(TinyH3MBuilderTest, EmptyROEFullLoad)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::ROE)
		.size(36, /*twoLevel*/ false)
		.name("EmptyROEFull")
		.difficulty(EMapDifficulty::NORMAL)
		.buildAndDump("EmptyROEFullLoad");

	auto loaded = loadMap(std::move(bytes));
	ASSERT_NE(loaded.map, nullptr);
	EXPECT_EQ(loaded.map->width, 36);
	EXPECT_EQ(loaded.map->height, 36);
	EXPECT_EQ(loaded.map->levels(), 1);
	EXPECT_TRUE(loaded.map->getHeroesOnMap().empty());
}

TEST(TinyH3MBuilderTest, EmptySODFullLoad)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::SOD)
		.size(36, /*twoLevel*/ false)
		.name("EmptySODFull")
		.difficulty(EMapDifficulty::NORMAL)
		.buildAndDump("EmptySODFullLoad");

	auto loaded = loadMap(std::move(bytes));
	ASSERT_NE(loaded.map, nullptr);
	EXPECT_EQ(loaded.map->width, 36);
	EXPECT_EQ(loaded.map->height, 36);
	EXPECT_EQ(loaded.map->levels(), 1);
	EXPECT_TRUE(loaded.map->getHeroesOnMap().empty());
}

TEST(TinyH3MBuilderTest, AllSupportedObjectsLoad)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	// One instance of every object kind the builder currently emits. Acceptance
	// bar is "CMapLoaderH3M::loadMap returns a non-null CMap" — per-type body
	// assertions live in dedicated tests.
	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::SOD)
		.size(36, /*twoLevel*/ false)
		.name("AllObjects")
		.playerActive(PlayerColor(0))
		.randomTown ({ 5,  5, 0}, PlayerColor(0))
		.monster    ({10, 10, 0}, CreatureID(27), /*count*/ 7) // Gold Dragon
		.resource   ({11, 10, 0}, GameResID(GameResID::GOLD), /*amount*/ 1000)
		.artifact   ({12, 10, 0}, ArtifactID(7))               // Centaur Axe — first artifact with a map sprite
		.keymaster  ({15, 15, 0}, /*color*/ 0)
		.borderGuard({16, 15, 0}, /*color*/ 0)
		.borderGate ({17, 15, 0}, /*color*/ 0)
		.questGuard ({20, 20, 0})
		.seerHut    ({22, 22, 0})
		.buildAndDump("AllSupportedObjectsLoad");

	auto loaded = loadMap(std::move(bytes));
	ASSERT_NE(loaded.map, nullptr);
	EXPECT_EQ(loaded.map->width, 36);
	// 1 town + 1 monster + 1 resource + 1 artifact + 3 border + 1 quest guard + 1 seer = 9
	size_t live = 0;
	for(const auto & obj : loaded.map->objects)
		if(obj) ++live;
	EXPECT_EQ(live, 9u);
}

namespace
{
template<class T>
const T * findFirst(const CMap & map)
{
	for(const auto & obj : map.objects)
	{
		if(const auto * casted = dynamic_cast<const T *>(obj.get()))
			return casted;
	}
	return nullptr;
}

template<class T>
std::vector<const T *> findAll(const CMap & map)
{
	std::vector<const T *> out;
	for(const auto & obj : map.objects)
	{
		if(const auto * casted = dynamic_cast<const T *>(obj.get()))
			out.push_back(casted);
	}
	return out;
}
}

TEST(TinyH3MBuilderTest, HeroesPlacement)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	// Fixed hero (Orrin, type 0) owned by red, plus a random hero owned by blue.
	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::SOD)
		.size(36, /*twoLevel*/ false)
		.name("HeroesPlacement")
		.playerActive(PlayerColor(0))
		.playerActive(PlayerColor(1))
		.hero      ({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
		.randomHero({6, 6, 0}, PlayerColor(1))
		.buildAndDump("HeroesPlacement");

	auto loaded = loadMap(std::move(bytes));
	ASSERT_NE(loaded.map, nullptr);

	const auto heroes = findAll<CGHeroInstance>(*loaded.map);
	ASSERT_EQ(heroes.size(), 2u);

	const CGHeroInstance * fixed = nullptr;
	const CGHeroInstance * random = nullptr;
	for(const auto * h : heroes)
	{
		if(h->getOwner() == PlayerColor(0))
			fixed = h;
		else if(h->getOwner() == PlayerColor(1))
			random = h;
	}

	ASSERT_NE(fixed, nullptr);
	ASSERT_NE(random, nullptr);
	EXPECT_EQ(fixed->getHeroTypeID(), HeroTypeID(0));
	EXPECT_EQ(fixed->anchorPos(), int3(5, 5, 0));
	EXPECT_EQ(random->anchorPos(), int3(6, 6, 0));
	EXPECT_EQ(loaded.map->getObjectiveObjectFrom(fixed->anchorPos(), Obj::HERO), fixed);
}

TEST(TinyH3MBuilderTest, SpellScrollLoads)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	// SpellID 15 = Magic Arrow (always available, no expansion required).
	const SpellID spell{15};

	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::SOD)
		.size(36, /*twoLevel*/ false)
		.name("ScrollMagicArrow")
		.scroll({10, 10, 0}, spell)
		.buildAndDump("SpellScrollLoads");

	auto loaded = loadMap(std::move(bytes));
	ASSERT_NE(loaded.map, nullptr);

	const auto * scroll = findFirst<CGArtifact>(*loaded.map);
	ASSERT_NE(scroll, nullptr);
	EXPECT_EQ(scroll->anchorPos(), int3(10, 10, 0));

	const auto * inst = scroll->getArtifactInstance();
	ASSERT_NE(inst, nullptr);
	EXPECT_EQ(inst->getScrollSpellID(), spell);
}

TEST(TinyH3MBuilderTest, HeroCustomisation)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	// Hero with garrison, experience, primary skills, and a backpack artifact.
	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::SOD)
		.size(36, /*twoLevel*/ false)
		.name("HeroCustom")
		.playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
		.heroGarrison({{CreatureID(0), 10}, {CreatureID(1), 5}}) // 10 pikemen + 5 archers
		.heroExperience(40000)                                    // ~level 5
		.heroPrimary(5, 3, 1, 2)
		.heroBackpack({ArtifactID(7)})                            // Centaur Axe in backpack
		.buildAndDump("HeroCustomisation");

	auto loaded = loadMap(std::move(bytes));
	ASSERT_NE(loaded.map, nullptr);

	const auto * hero = findFirst<CGHeroInstance>(*loaded.map);
	ASSERT_NE(hero, nullptr);
	EXPECT_EQ(hero->exp, 40000);
	// Garrison: 7 slots, first two populated.
	EXPECT_TRUE(hero->hasStackAtSlot(SlotID(0)));
	EXPECT_TRUE(hero->hasStackAtSlot(SlotID(1)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 10);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 5);
}

TEST(TinyH3MBuilderTest, DimensionDoorHeroLoadout)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	// SpellID 8 = Dimension Door. Keep this tiny generated map as an in-repo
	// DD fixture foundation instead of relying only on external test maps.
	const SpellID dimensionDoor{8};

	auto bytes = TinyH3M::TinyH3MBuilder(EMapFormat::SOD)
		.size(36, /*twoLevel*/ false)
		.name("DimensionDoorHero")
		.playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
		.heroPrimary(10, 10, 10, 50)
		.heroSecondarySkills({{SecondarySkill::AIR_MAGIC, 3}})
		.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
		.heroSpells({dimensionDoor})
		.buildAndDump("DimensionDoorHeroLoadout");

	auto loaded = loadMap(std::move(bytes));
	ASSERT_NE(loaded.map, nullptr);

	const auto * hero = findFirst<CGHeroInstance>(*loaded.map);
	ASSERT_NE(hero, nullptr);
	EXPECT_TRUE(hero->hasSpellbook());
	EXPECT_TRUE(hero->spellbookContainsSpell(dimensionDoor));
	EXPECT_EQ(hero->getSecSkillLevel(SecondarySkill::AIR_MAGIC), 3);
}

TEST(TinyH3MBuilderTest, KillCreatureQuest)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	// Monster + quest guard that targets the monster's wire identifier.
	TinyH3M::TinyH3MBuilder b(EMapFormat::SOD);
	b.size(36).name("KillQuest")
		.playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
		.monster({10, 10, 0}, CreatureID(27), 3); // Gold Dragons
	const auto target = b.lastHandle();
	ASSERT_NE(target.wireIdentifier, 0u);

	b.questGuard({15, 15, 0}, TinyH3M::TinyH3MBuilder::missionKillCreature(target)
		.withLastDay(10)
		.withFirstVisitText("Slay the dragons"));

	auto loaded = loadMap(b.buildAndDump("KillCreatureQuest"));
	ASSERT_NE(loaded.map, nullptr);

	const auto * guard = findFirst<QuestGuard>(*loaded.map);
	ASSERT_NE(guard, nullptr);
	EXPECT_EQ(guard->getQuest().lastDay, 10);
	// Loader resolves the uint32 wire id to an ObjectInstanceID in afterRead;
	// the resolved target lives in quest.mission.destroyedObjects once mapping completes.
	EXPECT_FALSE(guard->getQuest().mission.destroyedObjects.empty());
}

namespace
{
using TownArmy = std::vector<std::pair<CreatureID, uint16_t>>;

std::unique_ptr<CGameState> initializeTinyMap(std::vector<uint8_t> bytes, ServicesMock & services, int seed)
{
	MapServiceTinyH3M mapService(std::move(bytes), nullptr);
	StartInfo info;
	info.mapname = "tiny";
	info.mode = EStartMode::NEW_GAME;
	info.setDifficultyLevel(0);
	auto header = mapService.loadMapHeader(ResourcePath(info.mapname));
	for(int i = 0; i < static_cast<int>(header->players.size()); ++i)
	{
		const auto & settings = header->players[i];
		if(!settings.canHumanPlay && !settings.canComputerPlay)
			continue;
		auto & player = info.playerInfos[PlayerColor(i)];
		player.color = PlayerColor(i);
		if(i == 0)
			player.connectedPlayerIDs.insert(static_cast<PlayerConnectionID>(0));
		player.name = "Player";
		player.bonus = PlayerStartingBonus::GOLD;
		player.castle = settings.defaultCastle();
		player.hero = settings.defaultHero();
	}

	auto state = std::make_unique<CGameState>();
	state->preInit(&services);
	GameRandomizer randomizer(*state);
	randomizer.setSeed(seed);
	Load::ProgressAccumulator progress;
	state->init(&mapService, &info, randomizer, progress, false);
	return state;
}

/// Exercises the H3M reader and the real new-game initialization, not editor-only loading.
class TinyH3MTownGarrisonTest : public ::testing::TestWithParam<EMapFormat>
{
protected:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }
	ServicesMock services;

	LoadedMap loadTown(const std::optional<TownArmy> & army)
	{
		TinyH3M::TinyH3MBuilder builder(GetParam());
		builder.size(36).name("TownArmyPersistence")
			.town({5, 5, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL);
		if(army)
			builder.townGarrison(*army);
		return loadMap(builder.build());
	}

	CGTownInstance * loadedTown(LoadedMap & loaded) const
	{
		return dynamic_cast<CGTownInstance *>(loaded.map->objects.front().get());
	}

	std::unique_ptr<CGameState> initializeTown(const std::optional<TownArmy> & army, PlayerColor owner, int seed)
	{
		TinyH3M::TinyH3MBuilder builder(GetParam());
		builder.size(36).name("TownInitialGarrison")
			.playerActive(PlayerColor(0))
			.town({5, 5, 0}, FactionID::CASTLE, PlayerColor(0))
			.town({20, 20, 0}, FactionID::CASTLE, owner);
		if(army)
			builder.townGarrison(*army);
		builder.hero({8, 8, 0}, HeroTypeID(0), PlayerColor(0));

		return initializeTinyMap(builder.build(), services, seed);
	}

	const CGTownInstance * targetTown(const CGameState & state) const
	{
		// The fixture's second object is the target; the first is the human's starting town.
		return dynamic_cast<const CGTownInstance *>(state.getMap().objects.at(1).get());
	}
};

TEST_P(TinyH3MTownGarrisonTest, ParserDistinguishesArmyPresenceAndPreservesFollowingObjects)
{
	for(bool randomTown : {false, true})
	{
		SCOPED_TRACE(randomTown ? "random town" : "fixed town");
		auto bytesFor = [&](const std::optional<TownArmy> & army)
		{
			TinyH3M::TinyH3MBuilder builder(GetParam());
			builder.size(36).name("TownArmyWire");
			if(randomTown)
				builder.randomTown({5, 5, 0}, PlayerColor::NEUTRAL);
			else
				builder.town({5, 5, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL);
			if(army)
				builder.townGarrison(*army);
			// A following object detects an incorrectly omitted/mis-sized army payload.
			builder.resource({15, 15, 0}, GameResID(GameResID::WOOD), 1234);
			return builder.build();
		};

		auto absentBytes = bytesFor(std::nullopt);
		auto emptyBytes = bytesFor(TownArmy{});
		// Exercise both ends of the seven-slot payload, including empty interior slots.
		TownArmy customArmy(7, {CreatureID::NONE, 0});
		customArmy.front() = {CreatureID(0), 17};
		customArmy.back() = {CreatureID(1), 23};
		auto customBytes = bytesFor(customArmy);
		const size_t armyBytes = GetParam() == EMapFormat::ROE ? 21 : 28;
		EXPECT_EQ(emptyBytes.size(), absentBytes.size() + armyBytes);
		EXPECT_EQ(customBytes.size(), emptyBytes.size());

		auto absent = loadMap(std::move(absentBytes));
		auto empty = loadMap(std::move(emptyBytes));
		auto custom = loadMap(std::move(customBytes));
		for(const CMap * map : {absent.map.get(), empty.map.get(), custom.map.get()})
		{
			ASSERT_NE(map, nullptr);
			const auto * town = findFirst<CGTownInstance>(*map);
			ASSERT_NE(town, nullptr);
			EXPECT_EQ(town->getOwner(), PlayerColor::NEUTRAL);
			EXPECT_EQ(town->formation, EArmyFormation::LOOSE);
			const auto * resource = findFirst<CGResource>(*map);
			ASSERT_NE(resource, nullptr);
			EXPECT_EQ(resource->getAmount(), 1234u);
		}
		EXPECT_EQ(findFirst<CGTownInstance>(*absent.map)->stacksCount(), 0);
		EXPECT_EQ(findFirst<CGTownInstance>(*empty.map)->stacksCount(), 0);
		EXPECT_FALSE(findFirst<CGTownInstance>(*absent.map)->customInitialGarrison);
		EXPECT_TRUE(findFirst<CGTownInstance>(*empty.map)->customInitialGarrison);
		const auto * town = findFirst<CGTownInstance>(*custom.map);
		EXPECT_TRUE(town->customInitialGarrison);
		ASSERT_EQ(town->stacksCount(), 2);
		EXPECT_EQ(town->getStack(SlotID(0)).getCreatureID(), CreatureID(0));
		EXPECT_EQ(town->getStackCount(SlotID(0)), 17);
		EXPECT_EQ(town->getStack(SlotID(6)).getCreatureID(), CreatureID(1));
		EXPECT_EQ(town->getStackCount(SlotID(6)), 23);
	}
}

TEST_P(TinyH3MTownGarrisonTest, RealInitializationHonorsExplicitEmptyWithoutChangingOtherArmies)
{
	// An unspecified neutral town may legitimately roll no guards. Find a bounded,
	// seeded positive control through real initialization, then replay that exact
	// seed with only the target's army-presence flag changed. Record it in test XML.
	std::optional<int> guardSeed;
	std::unique_ptr<CGameState> absent;
	for(int seed = 0; seed < 32; ++seed)
	{
		auto candidate = initializeTown(std::nullopt, PlayerColor::NEUTRAL, seed);
		const auto * town = targetTown(*candidate);
		ASSERT_NE(town, nullptr);
		if(town->stacksCount() > 0)
		{
			guardSeed = seed;
			absent = std::move(candidate);
			break;
		}
	}
	ASSERT_TRUE(guardSeed.has_value()) << "No seeded positive control found; do not weaken the empty-army assertion";
	RecordProperty("neutralGuardSeed", *guardSeed);
	SCOPED_TRACE("neutral guard seed " + std::to_string(*guardSeed));
	ASSERT_GT(targetTown(*absent)->stacksCount(), 0);

	auto repeat = initializeTown(std::nullopt, PlayerColor::NEUTRAL, *guardSeed);
	ASSERT_NE(targetTown(*repeat), nullptr);
	ASSERT_EQ(targetTown(*repeat)->getCreatureMap(), targetTown(*absent)->getCreatureMap());
	for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
	{
		if(!targetTown(*absent)->slotEmpty(SlotID(slot)))
		{
			EXPECT_EQ(targetTown(*repeat)->getStackCount(SlotID(slot)), targetTown(*absent)->getStackCount(SlotID(slot)));
		}
	}

	auto empty = initializeTown(TownArmy{}, PlayerColor::NEUTRAL, *guardSeed);
	ASSERT_NE(targetTown(*empty), nullptr);
	EXPECT_EQ(targetTown(*empty)->stacksCount(), 0) << "Explicit empty H3M army must bypass initial neutral guards";

	auto custom = initializeTown(TownArmy{{CreatureID(0), 17}}, PlayerColor::NEUTRAL, *guardSeed);
	const auto * customTown = targetTown(*custom);
	ASSERT_NE(customTown, nullptr);
	ASSERT_EQ(customTown->stacksCount(), 1);
	EXPECT_EQ(customTown->getStack(SlotID(0)).getCreatureID(), CreatureID(0));
	EXPECT_EQ(customTown->getStackCount(SlotID(0)), 17);

	for(const std::optional<TownArmy> & army : {std::optional<TownArmy>{}, std::optional<TownArmy>{TownArmy{}}})
	{
		auto owned = initializeTown(army, PlayerColor(0), *guardSeed);
		ASSERT_NE(targetTown(*owned), nullptr);
		EXPECT_EQ(targetTown(*owned)->stacksCount(), 0) << "Owned towns never receive initial neutral guards";
	}
}

TEST_P(TinyH3MTownGarrisonTest, JsonPreservesExplicitEmptyAndLegacyDefaults)
{
	for(bool custom : {false, true})
	{
		auto source = loadTown(custom ? std::optional<TownArmy>{TownArmy{}} : std::nullopt);
		auto * town = loadedTown(source);
		ASSERT_NE(town, nullptr);
		ASSERT_EQ(town->customInitialGarrison, custom);
		JsonNode node; // A fresh node ensures omitted defaults cannot leave stale keys.
		JsonSerializer writer(nullptr, node);
		town->CGObjectInstance::serializeJson(writer);
		EXPECT_EQ(node["options"].Struct().count("customInitialGarrison"), custom ? 1u : 0u);
		EXPECT_EQ(node["options"].Struct().count("army"), 0u);

		auto destination = loadTown(std::nullopt);
		auto * restored = loadedTown(destination);
		ASSERT_NE(restored, nullptr);
		restored->customInitialGarrison = !custom;
		JsonDeserializer reader(nullptr, node);
		restored->CGObjectInstance::serializeJson(reader);
		EXPECT_EQ(restored->customInitialGarrison, custom);
		EXPECT_EQ(restored->stacksCount(), 0);
	}

	// Missing, false, null, non-bool, and a legacy empty army all retain legacy defaults.
	for(int variant = 0; variant < 5; ++variant)
	{
		SCOPED_TRACE(variant);
		JsonNode node;
		if(variant == 1)
			node["options"]["customInitialGarrison"].Bool() = false;
		if(variant == 2)
			node["options"]["customInitialGarrison"] = JsonNode();
		if(variant == 3)
			node["options"]["customInitialGarrison"].String() = "true";
		if(variant == 4)
			node["options"]["army"].Vector();
		auto destination = loadTown(std::nullopt);
		auto * restored = loadedTown(destination);
		ASSERT_NE(restored, nullptr);
		restored->customInitialGarrison = true;
		JsonDeserializer reader(nullptr, node);
		restored->CGObjectInstance::serializeJson(reader);
		EXPECT_FALSE(restored->customInitialGarrison);
		EXPECT_EQ(restored->stacksCount(), 0);
	}

	auto source = loadTown(TownArmy{{CreatureID(0), 17}});
	auto * town = loadedTown(source);
	ASSERT_NE(town, nullptr);
	JsonNode legacy;
	JsonSerializer writer(nullptr, legacy);
	town->CGObjectInstance::serializeJson(writer);
	legacy["options"].Struct().erase("customInitialGarrison");
	auto destination = loadTown(std::nullopt);
	auto * restored = loadedTown(destination);
	ASSERT_NE(restored, nullptr);
	restored->customInitialGarrison = true;
	JsonDeserializer reader(nullptr, legacy);
	restored->CGObjectInstance::serializeJson(reader);
	EXPECT_FALSE(restored->customInitialGarrison);
	ASSERT_EQ(restored->stacksCount(), 1);
	EXPECT_EQ(restored->getStack(SlotID(0)).getCreatureID(), CreatureID(0));
	EXPECT_EQ(restored->getStackCount(SlotID(0)), 17);
}

TEST_P(TinyH3MTownGarrisonTest, BinaryPreservesCurrentFlagAndDefaultsLegacyWithoutMutatingWriter)
{
	for(auto version : {ESerializationVersion::CURRENT, ESerializationVersion::RECORD_TEXTS_METASTRING})
	{
		SCOPED_TRACE(static_cast<int>(version));
		const std::vector<std::optional<TownArmy>> armies = {
			std::nullopt, TownArmy{}, TownArmy{{CreatureID(0), 17}}
		};
		for(const auto & army : armies)
		{
			auto source = loadTown(army);
			auto * town = loadedTown(source);
			ASSERT_NE(town, nullptr);
			const bool originalFlag = town->customInitialGarrison;
			ASSERT_EQ(originalFlag, army.has_value());
			CMemorySerializer memory;
			memory.oser.version = version;
			memory.iser.version = version;
			const uint32_t sentinel = 0x73ac490e;
			memory.oser & *town;
			memory.oser & sentinel;
			EXPECT_EQ(town->customInitialGarrison, originalFlag) << "Legacy writes must not mutate the source";

			auto destination = loadTown(std::nullopt);
			auto * restored = loadedTown(destination);
			ASSERT_NE(restored, nullptr);
			restored->customInitialGarrison = true;
			memory.iser.cb = destination.cb.get();
			memory.iser & *restored;
			uint32_t readSentinel = 0;
			memory.iser & readSentinel;
			EXPECT_EQ(readSentinel, sentinel) << "Town serialization must preserve the following field";
			EXPECT_EQ(restored->customInitialGarrison, version == ESerializationVersion::CURRENT && originalFlag);
			if(army && !army->empty())
			{
				ASSERT_EQ(restored->stacksCount(), 1);
				EXPECT_EQ(restored->getStack(SlotID(0)).getCreatureID(), CreatureID(0));
				EXPECT_EQ(restored->getStackCount(SlotID(0)), 17);
			}
			else
			{
				EXPECT_EQ(restored->stacksCount(), 0);
			}
		}
	}
}

TEST(TinyH3MBuilderTest, ExportNeutralTownGarrisonFixtures)
{
	const char * optIn = std::getenv("NH_EXPORT_TOWN_GARRISON_FIXTURES");
	if(!optIn || std::string(optIn) != "1")
	{
		GTEST_SKIP() << "Build-owned diagnostic export requires NH_EXPORT_TOWN_GARRISON_FIXTURES=1";
	}

	struct Fixture
	{
		std::string name;
		std::optional<TownArmy> army;
	};
	const std::vector<Fixture> fixtures = {
		{"NHGap1ExplicitEmptySOD", TownArmy{}},
		{"NHGap1CustomSOD", TownArmy{{CreatureID(0), 17}}},
		{"NHGap1UnspecifiedSOD", std::nullopt}
	};
	ServicesMock services;
	std::vector<TinyH3M::TinyH3MBuilder> builders;
	std::vector<std::vector<uint8_t>> validatedBytes;

	// Validate all three authored maps before writing any fixture. These are not
	// arbitrary states from the neutral-guard seed search or production savegames.
	for(const auto & fixture : fixtures)
	{
		SCOPED_TRACE(fixture.name);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).name(fixture.name)
			.playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.town({8, 10, 0}, FactionID::CASTLE, PlayerColor(0))
			.town({20, 10, 0}, FactionID::CASTLE, PlayerColor::NEUTRAL);
		if(fixture.army)
			builder.townGarrison(*fixture.army);
		builder.town({30, 30, 0}, FactionID::CASTLE, PlayerColor(1))
			.hero({17, 10, 0}, HeroTypeID(0), PlayerColor(0));
		auto bytes = builder.build();
		auto parsed = loadMap(bytes);
		ASSERT_NE(parsed.map, nullptr);
		ASSERT_TRUE(parsed.map->players[0].canHumanPlay);
		ASSERT_TRUE(parsed.map->players[1].canComputerPlay);
		ASSERT_EQ(parsed.map->objects.size(), 4u);
		const auto * parsedTarget = dynamic_cast<const CGTownInstance *>(parsed.map->objects[1].get());
		ASSERT_NE(parsedTarget, nullptr);
		ASSERT_EQ(parsedTarget->customInitialGarrison, fixture.army.has_value());
		ASSERT_EQ(parsedTarget->stacksCount(), fixture.army ? fixture.army->size() : 0u);

		// Seed zero is a native control, not a promise of the GUI's random starting seed.
		auto initialized = initializeTinyMap(bytes, services, 0);
		auto repeated = initializeTinyMap(bytes, services, 0);
		// initHeroes reserves additional object IDs for tavern-pool heroes. Those
		// null slots are not authored map objects; validate the four stable IDs below.
		ASSERT_GE(initialized->getMap().objects.size(), 4u);
		ASSERT_GE(repeated->getMap().objects.size(), 4u);
		const auto * target = dynamic_cast<const CGTownInstance *>(initialized->getMap().objects[1].get());
		const auto * repeatTarget = dynamic_cast<const CGTownInstance *>(repeated->getMap().objects[1].get());
		ASSERT_NE(target, nullptr);
		ASSERT_NE(repeatTarget, nullptr);
		ASSERT_EQ(target->customInitialGarrison, fixture.army.has_value());
		ASSERT_EQ(target->getCreatureMap(), repeatTarget->getCreatureMap());
		for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
		{
			if(!target->slotEmpty(SlotID(slot)))
			{
				ASSERT_EQ(target->getStackCount(SlotID(slot)), repeatTarget->getStackCount(SlotID(slot)));
			}
		}
		for(const CMap * map : {parsed.map.get(), &initialized->getMap(), &repeated->getMap()})
		{
			const std::array<int3, 4> positions = {
				int3(8, 10, 0), int3(20, 10, 0), int3(30, 30, 0), int3(17, 10, 0)
			};
			const std::array<PlayerColor, 4> owners = {
				PlayerColor(0), PlayerColor::NEUTRAL, PlayerColor(1), PlayerColor(0)
			};
			for(size_t i = 0; i < positions.size(); ++i)
			{
				ASSERT_NE(map->objects[i], nullptr);
				ASSERT_EQ(map->objects[i]->id, ObjectInstanceID(static_cast<int>(i)));
				ASSERT_EQ(map->objects[i]->ID, parsed.map->objects[i]->ID);
				ASSERT_EQ(map->objects[i]->subID, parsed.map->objects[i]->subID);
				ASSERT_EQ(map->objects[i]->anchorPos(), positions[i]);
				ASSERT_EQ(map->objects[i]->getOwner(), owners[i]);
			}
		}
		if(fixture.army)
		{
			ASSERT_EQ(target->stacksCount(), fixture.army->size());
			if(!fixture.army->empty())
			{
				ASSERT_EQ(parsedTarget->getStack(SlotID(0)).getCreatureID(), CreatureID(0));
				ASSERT_EQ(parsedTarget->getStackCount(SlotID(0)), 17);
				ASSERT_EQ(target->getStack(SlotID(0)).getCreatureID(), CreatureID(0));
				ASSERT_EQ(target->getStackCount(SlotID(0)), 17);
			}
		}
		else
		{
			// Unspecified towns may roll zero guards; the paired regression above
			// independently establishes a seeded nonempty control for the flag fix.
			ASSERT_LE(target->stacksCount(), 4);
		}
		RecordProperty(fixture.name + "Seed", 0);
		RecordProperty(fixture.name + "InitialStacks", target->stacksCount());
		builders.push_back(std::move(builder));
		validatedBytes.push_back(std::move(bytes));
	}

	for(size_t i = 0; i < fixtures.size(); ++i)
	{
		SCOPED_TRACE(fixtures[i].name);
		const auto emitted = builders[i].buildAndDump(fixtures[i].name);
		ASSERT_EQ(emitted, validatedBytes[i]);

		const auto path = VCMIDirs::get().userCachePath() / "testMaps" / (fixtures[i].name + ".h3m");
		std::unique_ptr<gzFile_s, decltype(&gzclose)> input(gzopen(path.string().c_str(), "rb"), &gzclose);
		ASSERT_NE(input, nullptr) << path.string();
		ASSERT_EQ(gzdirect(input.get()), 0) << "Export must be gzip, not a transparent raw stream";
		std::vector<uint8_t> diskBytes;
		std::array<uint8_t, 4096> buffer;
		int count;
		while((count = gzread(input.get(), buffer.data(), static_cast<unsigned>(buffer.size()))) > 0)
			diskBytes.insert(diskBytes.end(), buffer.begin(), buffer.begin() + count);
		int errorCode = Z_OK;
		const char * error = gzerror(input.get(), &errorCode);
		ASSERT_EQ(count, 0) << error;
		ASSERT_TRUE(errorCode == Z_OK || errorCode == Z_STREAM_END) << error;
		ASSERT_NE(gzeof(input.get()), 0);
		ASSERT_EQ(gzclose(input.release()), Z_OK);
		ASSERT_EQ(diskBytes, validatedBytes[i]) << "Exported gzip must contain the exact prevalidated map";
	}
}

TEST(TinyH3MBuilderTest, ExportCabirManualPreviewMap)
{
	const char * outputEnv = std::getenv("NH_CABIR_MANUAL_PREVIEW_MAP_OUTPUT");
	if(!outputEnv || outputEnv[0] == '\0')
		GTEST_SKIP() << "Set NH_CABIR_MANUAL_PREVIEW_MAP_OUTPUT to an unused .h3m path under this repository's build/ directory to export the manual preview map";

	const std::filesystem::path outputPath(outputEnv);
	ASSERT_TRUE(outputPath.is_absolute()) << outputPath;
	ASSERT_EQ(outputPath.extension(), ".h3m") << outputPath;
	ASSERT_FALSE(std::filesystem::exists(outputPath)) << "Refusing to overwrite an existing map: " << outputPath;
	ASSERT_FALSE(std::filesystem::is_symlink(std::filesystem::symlink_status(outputPath)))
		<< "Refusing to follow an output symlink: " << outputPath;
	ASSERT_TRUE(std::filesystem::is_directory(outputPath.parent_path()))
		<< "Create the private ignored output directory first: " << outputPath.parent_path();

	// Only write an explicit private build artifact. Canonicalize the directory
	// so a symlink cannot redirect this opt-in export outside the ignored tree.
	std::filesystem::path repositoryRoot;
	for(auto candidate = std::filesystem::current_path(); !candidate.empty(); candidate = candidate.parent_path())
	{
		if(std::filesystem::exists(candidate / "CMakeLists.txt")
			&& std::filesystem::exists(candidate / "test/map/TinyH3MBuilderTest.cpp"))
		{
			repositoryRoot = candidate;
			break;
		}
		if(candidate == candidate.parent_path())
			break;
	}
	ASSERT_FALSE(repositoryRoot.empty()) << "Could not locate the repository root from the test working directory";

	std::error_code canonicalError;
	const auto canonicalBuild = std::filesystem::weakly_canonical(repositoryRoot / "build", canonicalError);
	ASSERT_FALSE(canonicalError) << canonicalError.message();
	const auto canonicalOutputParent = std::filesystem::weakly_canonical(outputPath.parent_path(), canonicalError);
	ASSERT_FALSE(canonicalError) << canonicalError.message();
	const auto relativeOutputParent = canonicalOutputParent.lexically_relative(canonicalBuild);
	ASSERT_FALSE(relativeOutputParent.empty()) << canonicalOutputParent;
	ASSERT_FALSE(relativeOutputParent.is_absolute()) << canonicalOutputParent;
	ASSERT_NE(*relativeOutputParent.begin(), std::filesystem::path(".."))
		<< "Output must stay below the ignored repository build/ directory: " << outputPath;

	const auto solmyr = HeroTypeID(HeroTypeID::decode("core:solmyr"));
	const auto valeska = HeroTypeID(HeroTypeID::decode("core:valeska"));
	const auto cabir = CreatureID(CreatureID::decode("core:gremlin"));
	const auto cabirMaster = CreatureID(CreatureID::decode("core:masterGremlin"));
	const char * combinedEnv = std::getenv("NH_CABIR_WISP_MANUAL_PREVIEW");
	const bool combined = combinedEnv && std::string_view(combinedEnv) == "1";
	const auto wispPreview = CreatureID(CreatureID::decode("core:psychicElemental"));
	const auto wispUpgradePreview = CreatureID(CreatureID::decode("core:magicElemental"));
	std::vector<std::pair<CreatureID, uint16_t>> previewArmy{{cabir, 5}, {cabirMaster, 5}};
	if(combined)
	{
		previewArmy.emplace_back(wispPreview, 2);
		previewArmy.emplace_back(wispUpgradePreview, 2);
	}
	const auto weakNeutral = CreatureID(CreatureID::decode("core:peasant"));
	const auto pikeman = CreatureID(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false)
		.name(combined ? "Cabir and Wisp Art Preview" : "New Horizons Cabir Manual Preview")
		.description(combined
			? "Play Red as Solmyr. Your army has both Cabir and both Wisp forms. Attack the nearby Peasants to preview them. Wisp gameplay is borrowed and Cabir missing states are placeholders. Use only the separate creature-preview launcher and start a new game."
			: "Play Red as Solmyr. The single nearby Peasant is the preview battle; Blue's Valeska is far away so the scenario does not end immediately.")
		.difficulty(EMapDifficulty::NORMAL)
		.playerActive(PlayerColor(0))
		.playerActive(PlayerColor(1))
		.hero({8, 8, 0}, solmyr, PlayerColor(0))
		.heroExperience(0)
		.heroGarrison(previewArmy)
		.monster({9, 8, 0}, weakNeutral, combined ? 40 : 1, 3)
		.hero({30, 30, 0}, valeska, PlayerColor(1))
		.heroExperience(0)
		.heroGarrison({{pikeman, 5}});

	const auto bytes = builder.build();
	ASSERT_FALSE(bytes.empty());
	ASSERT_LE(bytes.size(), static_cast<size_t>(std::numeric_limits<int>::max()));

	const auto validateLoadedMap = [&](std::vector<uint8_t> mapBytes)
	{
		auto loaded = loadMap(std::move(mapBytes));
		ASSERT_NE(loaded.map, nullptr);
		ASSERT_EQ(loaded.map->width, 36);
		ASSERT_EQ(loaded.map->height, 36);
		ASSERT_EQ(loaded.map->levels(), 1);
		ASSERT_TRUE(loaded.map->players[0].canHumanPlay);
		ASSERT_TRUE(loaded.map->players[1].canComputerPlay);

		const auto heroes = findAll<CGHeroInstance>(*loaded.map);
		ASSERT_EQ(heroes.size(), 2u);
		const CGHeroInstance * redHero = nullptr;
		const CGHeroInstance * blueHero = nullptr;
		for(const auto * hero : heroes)
		{
			if(hero->getOwner() == PlayerColor(0))
				redHero = hero;
			else if(hero->getOwner() == PlayerColor(1))
				blueHero = hero;
		}

		ASSERT_NE(redHero, nullptr);
		EXPECT_EQ(redHero->getHeroTypeID(), solmyr);
		EXPECT_EQ(redHero->anchorPos(), int3(8, 8, 0));
		ASSERT_EQ(redHero->stacksCount(), combined ? 4 : 2);
		EXPECT_EQ(redHero->getStack(SlotID(0)).getCreatureID(), cabir);
		EXPECT_EQ(redHero->getStackCount(SlotID(0)), 5);
		EXPECT_EQ(redHero->getStack(SlotID(1)).getCreatureID(), cabirMaster);
		EXPECT_EQ(redHero->getStackCount(SlotID(1)), 5);
		if(combined)
		{
			EXPECT_EQ(redHero->getStack(SlotID(2)).getCreatureID(), wispPreview);
			EXPECT_EQ(redHero->getStack(SlotID(3)).getCreatureID(), wispUpgradePreview);
			EXPECT_EQ(redHero->getStackCount(SlotID(2)), 2);
			EXPECT_EQ(redHero->getStackCount(SlotID(3)), 2);
		}

		ASSERT_NE(blueHero, nullptr);
		EXPECT_EQ(blueHero->getHeroTypeID(), valeska);
		EXPECT_EQ(blueHero->anchorPos(), int3(30, 30, 0));

		const auto monsters = findAll<CGCreature>(*loaded.map);
		ASSERT_EQ(monsters.size(), 1u);
		EXPECT_EQ(monsters.front()->anchorPos(), int3(9, 8, 0));
		EXPECT_EQ(monsters.front()->getCreatureID(), weakNeutral);
		EXPECT_EQ(monsters.front()->getStackCount(SlotID(0)), combined ? 40 : 1);
	};

	// Validate the authored map bytes before creating any output file.
	ASSERT_NO_FATAL_FAILURE(validateLoadedMap(bytes));

	const gzFile exportStream = gzopen(outputPath.string().c_str(), "wb");
	ASSERT_NE(exportStream, nullptr) << "Could not create private preview map: " << outputPath;
	const int written = gzwrite(exportStream, bytes.data(), static_cast<unsigned int>(bytes.size()));
	const int closeResult = gzclose(exportStream);
	ASSERT_EQ(written, static_cast<int>(bytes.size()));
	ASSERT_EQ(closeResult, Z_OK);

	std::unique_ptr<gzFile_s, decltype(&gzclose)> input(gzopen(outputPath.string().c_str(), "rb"), &gzclose);
	ASSERT_NE(input, nullptr) << outputPath;
	ASSERT_EQ(gzdirect(input.get()), 0) << "The exported .h3m must be gzip wrapped";
	std::vector<uint8_t> exportedBytes;
	std::array<uint8_t, 4096> buffer;
	int count = 0;
	while((count = gzread(input.get(), buffer.data(), static_cast<unsigned>(buffer.size()))) > 0)
		exportedBytes.insert(exportedBytes.end(), buffer.begin(), buffer.begin() + count);
	int errorCode = Z_OK;
	const char * error = gzerror(input.get(), &errorCode);
	ASSERT_EQ(count, 0) << error;
	ASSERT_TRUE(errorCode == Z_OK || errorCode == Z_STREAM_END) << error;
	ASSERT_NE(gzeof(input.get()), 0);
	ASSERT_EQ(gzclose(input.release()), Z_OK);
	ASSERT_EQ(exportedBytes, bytes) << "The private .h3m must contain exactly the validated map";
	ASSERT_NO_FATAL_FAILURE(validateLoadedMap(std::move(exportedBytes)));
}

TEST(TinyH3MBuilderTest, ExportCabirAndWispCompleteHandoffPreviewVMap)
{
	const char * outputEnv = std::getenv("NH_CREATURE_HANDOFF_PREVIEW_MAP_OUTPUT");
	if(!outputEnv || outputEnv[0] == '\0')
		GTEST_SKIP() << "Set NH_CREATURE_HANDOFF_PREVIEW_MAP_OUTPUT to an unused absolute .vmap path below build/";

	const std::filesystem::path outputPath(outputEnv);
	ASSERT_TRUE(outputPath.is_absolute()) << outputPath;
	ASSERT_EQ(outputPath.extension(), ".vmap") << outputPath;
	ASSERT_FALSE(std::filesystem::exists(outputPath)) << "Refusing to overwrite an existing map: " << outputPath;
	ASSERT_FALSE(std::filesystem::is_symlink(std::filesystem::symlink_status(outputPath)))
		<< "Refusing to follow an output symlink: " << outputPath;
	ASSERT_TRUE(std::filesystem::is_directory(outputPath.parent_path()))
		<< "Create the private ignored output directory first: " << outputPath.parent_path();

	std::filesystem::path repositoryRoot;
	for(auto candidate = std::filesystem::current_path(); !candidate.empty(); candidate = candidate.parent_path())
	{
		if(std::filesystem::exists(candidate / "CMakeLists.txt")
			&& std::filesystem::exists(candidate / "test/map/TinyH3MBuilderTest.cpp"))
		{
			repositoryRoot = candidate;
			break;
		}
		if(candidate == candidate.parent_path())
			break;
	}
	ASSERT_FALSE(repositoryRoot.empty()) << "Could not locate the repository root from the test working directory";

	std::error_code canonicalError;
	const auto canonicalBuild = std::filesystem::weakly_canonical(repositoryRoot / "build", canonicalError);
	ASSERT_FALSE(canonicalError) << canonicalError.message();
	const auto canonicalOutputParent = std::filesystem::weakly_canonical(outputPath.parent_path(), canonicalError);
	ASSERT_FALSE(canonicalError) << canonicalError.message();
	const auto relativeOutputParent = canonicalOutputParent.lexically_relative(canonicalBuild);
	ASSERT_FALSE(relativeOutputParent.empty()) << canonicalOutputParent;
	ASSERT_FALSE(relativeOutputParent.is_absolute()) << canonicalOutputParent;
	ASSERT_NE(*relativeOutputParent.begin(), std::filesystem::path(".."))
		<< "Output must stay below the ignored repository build/ directory: " << outputPath;

	const auto solmyr = HeroTypeID(HeroTypeID::decode("core:solmyr"));
	const auto valeska = HeroTypeID(HeroTypeID::decode("core:valeska"));
	const auto cabir = CreatureID(CreatureID::decode("core:gremlin"));
	const auto masterCabir = CreatureID(CreatureID::decode("core:masterGremlin"));
	const auto wisp = CreatureID(CreatureID::decode("new-horizons:wisp"));
	const auto greaterWisp = CreatureID(CreatureID::decode("new-horizons:wispUpgrade"));
	const auto mage = CreatureID(CreatureID::decode("core:mage"));
	const auto archMage = CreatureID(CreatureID::decode("core:archMage"));
	const auto psychicElemental = CreatureID(CreatureID::decode("core:psychicElemental"));
	const auto magicElemental = CreatureID(CreatureID::decode("core:magicElemental"));
	const auto peasant = CreatureID(CreatureID::decode("core:peasant"));
	const auto pikeman = CreatureID(CreatureID::decode("core:pikeman"));
	const std::array<CreatureID, 6> previewCreatures = {
		cabir, masterCabir, wisp, greaterWisp, mage, archMage
	};
	const std::array<TQuantity, 6> previewCounts = {5, 5, 2, 2, 1, 1};
	for(const auto & creature : previewCreatures)
		ASSERT_NE(creature.toCreature(), nullptr);

	// H3M cannot encode module creature IDs. Load a normal stock seed first, then
	// author only the test map's Red hero army before converting it to .vmap.
	auto seedBytes = TinyH3M::TinyH3MBuilder(EMapFormat::SOD)
		.size(36, false)
		.name("New Horizons Cabir and Wisp Preview")
		.description("Play Red as Solmyr. The nearby 40 Peasants are the preview battle; Blue's Valeska is far away. Red's six forms are Cabir, Master Cabir, Wisp, Greater Wisp, Mage, and Arch Mage; the Wisp identities are not borrowed Psychic or Magic Elemental aliases.")
		.difficulty(EMapDifficulty::NORMAL)
		.playerActive(PlayerColor(0))
		.playerActive(PlayerColor(1))
		.hero({8, 8, 0}, solmyr, PlayerColor(0))
		.heroGarrison({{cabir, 5}, {masterCabir, 5}, {psychicElemental, 2}, {magicElemental, 2}, {mage, 1}, {archMage, 1}})
		.monster({9, 8, 0}, peasant, 40, 3)
		.hero({30, 30, 0}, valeska, PlayerColor(1))
		.heroGarrison({{pikeman, 5}})
		.build();
	auto authoredMap = loadMap(std::move(seedBytes));
	ASSERT_NE(authoredMap.map, nullptr);
	CGHeroInstance * redHero = nullptr;
	for(const auto & object : authoredMap.map->objects)
	{
		auto * hero = dynamic_cast<CGHeroInstance *>(object.get());
		if(hero && hero->getOwner() == PlayerColor(0))
			redHero = hero;
	}
	ASSERT_NE(redHero, nullptr);

	redHero->clearSlots();
	for(size_t index = 0; index < previewCreatures.size(); ++index)
		ASSERT_TRUE(redHero->setCreature(SlotID(static_cast<int>(index)), previewCreatures[index], previewCounts[index]));
	ASSERT_EQ(redHero->stacksCount(), 6);
	for(size_t index = 0; index < previewCreatures.size(); ++index)
	{
		ASSERT_EQ(redHero->getStack(SlotID(static_cast<int>(index))).getCreatureID(), previewCreatures[index]);
		ASSERT_EQ(redHero->getStackCount(SlotID(static_cast<int>(index))), previewCounts[index]);
	}

	CMemoryBuffer serializedMap;
	{
		CMapSaverJson saver(&serializedMap);
		saver.saveMap(authoredMap.map);
	}
	ASSERT_GT(serializedMap.getSize(), 0);
	serializedMap.seek(0);
	CMapLoaderJson loader(&serializedMap);
	auto roundTripped = loader.loadMap(nullptr);
	ASSERT_NE(roundTripped, nullptr);
	const CGHeroInstance * roundTrippedRed = nullptr;
	for(const auto * hero : findAll<CGHeroInstance>(*roundTripped))
		if(hero->getOwner() == PlayerColor(0))
			roundTrippedRed = hero;
	ASSERT_NE(roundTrippedRed, nullptr);
	ASSERT_EQ(roundTrippedRed->stacksCount(), 6);
	for(size_t index = 0; index < previewCreatures.size(); ++index)
	{
		EXPECT_EQ(roundTrippedRed->getStack(SlotID(static_cast<int>(index))).getCreatureID(), previewCreatures[index]);
		EXPECT_EQ(roundTrippedRed->getStackCount(SlotID(static_cast<int>(index))), previewCounts[index]);
	}
	EXPECT_EQ(roundTrippedRed->getStack(SlotID(2)).getCreatureID(), wisp);
	EXPECT_EQ(roundTrippedRed->getStack(SlotID(3)).getCreatureID(), greaterWisp);
	const CGHeroInstance * roundTrippedBlue = nullptr;
	for(const auto * hero : findAll<CGHeroInstance>(*roundTripped))
		if(hero->getOwner() == PlayerColor(1))
			roundTrippedBlue = hero;
	ASSERT_NE(roundTrippedBlue, nullptr);
	EXPECT_EQ(roundTrippedBlue->getHeroTypeID(), valeska);
	EXPECT_EQ(roundTrippedBlue->anchorPos(), int3(30, 30, 0));
	const auto * roundTrippedPeasants = findFirst<CGCreature>(*roundTripped);
	ASSERT_NE(roundTrippedPeasants, nullptr);
	EXPECT_EQ(roundTrippedPeasants->getCreatureID(), peasant);
	EXPECT_EQ(roundTrippedPeasants->getStackCount(SlotID(0)), 40);

	std::ofstream output(outputPath, std::ios::binary);
	ASSERT_TRUE(output.is_open()) << "Could not create private preview map: " << outputPath;
	const auto & bytes = serializedMap.getBuffer();
	output.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	output.close();
	ASSERT_TRUE(output.good()) << "Failed writing private .vmap: " << outputPath;
}

INSTANTIATE_TEST_SUITE_P(OriginalFormats, TinyH3MTownGarrisonTest,
	::testing::Values(EMapFormat::ROE, EMapFormat::AB, EMapFormat::SOD));
}

TEST(TinyH3MBuilderTest, HotaBoxMovementIsReadOnTheNewHorizonsScale)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const std::array<int3, 5> places{int3(4, 4, 0), int3(8, 4, 0), int3(12, 4, 0), int3(16, 4, 0), int3(20, 4, 0)};
	TinyH3M::TinyH3MBuilder builder(EMapFormat::HOTA);
	builder.hotaVersion(5).size(36, false).name("BoxMovement");
	for(int mode = 0; mode < 5; ++mode)
		builder.pandora(places[mode], mode, 500);
	const auto loaded = loadMap(builder.buildAndDump("HotaBoxMovement"));
	ASSERT_NE(loaded.map, nullptr);
	constexpr std::array<int, 5> points{50, -50, 0, 50, 50};
	constexpr std::array<int, 5> percentages{-1, -1, 0, 0, -1};
	int found = 0;
	for(const auto * box : loaded.map->getObjects<CGPandoraBox>())
	{
		const auto mode = std::ranges::find(places, box->anchorPos()) - places.begin();
		ASSERT_LT(mode, 5);
		const auto & reward = box->configuration.info.back().reward;
		EXPECT_EQ(reward.movePoints, points[mode]) << "mode " << mode;
		EXPECT_EQ(reward.movePercentage, percentages[mode]) << "mode " << mode;
		++found;
	}
	EXPECT_EQ(found, 5);
}
