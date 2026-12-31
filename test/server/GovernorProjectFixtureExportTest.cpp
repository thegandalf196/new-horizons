/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/callback/EditorCallback.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/entities/creature/NewHorizonsCreatureCategoryRules.h"
#include "../../lib/filesystem/CZipLoader.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapping/CMapService.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/CSpell.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace
{
namespace fs = std::filesystem;

void assertGovernorFixtureShippingReferences(const JsonNode & node)
{
	if(node.isString())
		EXPECT_EQ(node.String().find("vcmi-test"), std::string::npos);
	if(node.isStruct())
		for(const auto & [key, value] : node.Struct())
		{
			EXPECT_EQ(key.find("vcmi-test"), std::string::npos);
			assertGovernorFixtureShippingReferences(value);
		}
	if(node.isVector())
		for(const auto & value : node.Vector())
			assertGovernorFixtureShippingReferences(value);
}

class GovernorProjectFixtureMapService final : public CMapService
{
	std::vector<uint8_t> bytes;
	MapListener & listener;
public:
	GovernorProjectFixtureMapService(std::vector<uint8_t> data, MapListener & observer)
		: bytes(std::move(data)), listener(observer) {}
	std::unique_ptr<CMap> loadMap(const ResourcePath & name, IGameInfoCallback * cb) const override
	{
		auto result = CMapService::loadMap(bytes.data(), static_cast<int>(bytes.size()),
			name.getName(), "core", "english", cb);
		listener.mapLoaded(result.get());
		return result;
	}
	std::unique_ptr<CMapHeader> loadMapHeader(const ResourcePath & name, bool = false) const override
	{
		return CMapService::loadMapHeader(bytes.data(), static_cast<int>(bytes.size()),
			name.getName(), "core", "english");
	}
};

class GovernorProjectFixtureExportTest : public TinyMapGameTest
{
protected:
	std::unique_ptr<GovernorProjectFixtureMapService> exportedService;
	Services * gameServices() override { return LIBRARY; }
	void TearDown() override
	{
		TinyMapGameTest::TearDown();
		exportedService.reset();
	}
	void loadExported(const fs::path & output)
	{
		std::ifstream input(output, std::ios::binary);
		ASSERT_TRUE(input.good());
		std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)),
			std::istreambuf_iterator<char>());
		ASSERT_FALSE(bytes.empty());
		exportedService = std::make_unique<GovernorProjectFixtureMapService>(std::move(bytes), *this);
		StartInfo start;
		start.mapname = "NHGovernorProjectsBeta14";
		start.mode = EStartMode::NEW_GAME;
		start.setDifficultyLevel(static_cast<ui8>(EMapDifficulty::EASY));
		const auto header = exportedService->loadMapHeader(ResourcePath(start.mapname));
		ASSERT_NE(header, nullptr);
		for(int index = 0; index < static_cast<int>(header->players.size()); ++index)
		{
			const auto & player = header->players[index];
			if(!player.canHumanPlay && !player.canComputerPlay)
				continue;
			auto & settings = start.playerInfos[PlayerColor(index)];
			settings.color = PlayerColor(index);
			if(index == 0)
				settings.connectedPlayerIDs.insert(PlayerConnectionID::FIRST_HUMAN);
			settings.name = "Player";
			settings.castle = player.defaultCastle();
			settings.hero = player.defaultHero();
			settings.bonus = PlayerStartingBonus::GOLD;
		}
		GameRandomizer randomizer(*gameState());
		Load::ProgressAccumulator progress;
		ASSERT_NO_THROW(gameState()->init(exportedService.get(), &start, randomizer, progress, false));
		const auto & settings = gameState()->getSettings();
		ASSERT_TRUE(settings.getBoolean(EGameSettings::TOWNS_GOVERNORS));
		ASSERT_FALSE(settings.getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC));
		ASSERT_EQ(settings.getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["initialRadii"].Vector().at(1).Integer(), 8);
		ASSERT_EQ(settings.getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["mineWork"].Vector().at(0).Integer(), 200);
		ASSERT_EQ(settings.getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["interregnumDays"].Integer(), 7);
		auto * town = expectAt<CGTownInstance>({8, 10, 0});
		auto * neighbor = expectAt<CGTownInstance>({18, 10, 0});
		auto * hostile = expectAt<CGTownInstance>({29, 28, 0});
		ASSERT_NE(town, nullptr);
		ASSERT_NE(neighbor, nullptr);
		ASSERT_NE(hostile, nullptr);
		ASSERT_EQ(town->getOwner(), PlayerColor(0));
		ASSERT_EQ(neighbor->getOwner(), PlayerColor(0));
		ASSERT_EQ(hostile->getOwner(), PlayerColor(1));
		ASSERT_EQ(town->mageGuildLevel(), 1);
		ASSERT_TRUE(town->hasBuilt(BuildingID::FORT));
		const auto * visitor = town->getVisitingHero();
		ASSERT_NE(visitor, nullptr);
		ASSERT_EQ(visitor->getHeroTypeID(), HeroTypeID(HeroTypeID::decode("core:solmyr")));
		ASSERT_TRUE(newHorizonsGovernors::canAppoint(*town, *visitor));
		ASSERT_GT(visitor->getSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:havocMagic"))), 0);
		const auto & map = gameState()->getMap();
		ASSERT_EQ(map.governorJurisdictionTown(town->visitablePos()), town->id);
		ASSERT_EQ(map.getTile({13, 13, 0}).getTerrainID(), ETerrainId::WATER);
		ASSERT_EQ(map.getTile({12, 8, 0}).getTerrainID(), ETerrainId::ROCK);
		ASSERT_EQ(map.governorJurisdictionTown({13, 13, 0}), town->id);
		ASSERT_EQ(map.governorJurisdictionTown({12, 8, 0}), town->id);
		ASSERT_EQ(map.governorJurisdictionTown(neighbor->visitablePos()), neighbor->id);
		ASSERT_EQ(map.governorJurisdictionTown(hostile->visitablePos()), hostile->id);
		const int3 overlap = (town->visitablePos() + neighbor->visitablePos()) / 2;
		ASSERT_EQ(map.governorJurisdictionTown(overlap), std::min(town->id, neighbor->id));
		for(const auto position : {int3(8, 15, 0), int3(11, 16, 0), int3(5, 15, 0)})
		{
			const auto * holding = findObjectAt(position);
			ASSERT_NE(holding, nullptr);
			ASSERT_EQ(holding->getOwner(), PlayerColor(0));
			ASSERT_EQ(map.governorJurisdictionTown(holding->visitablePos()), town->id);
			const auto type = holding->ID == Obj::MINE ? newHorizonsGovernors::ProjectType::MINE
				: newHorizonsGovernors::ProjectType::DWELLING;
			ASSERT_TRUE(newHorizonsGovernors::projectQuote(*town, type, holding->id));
			RecordProperty("holding" + std::to_string(holding->id.getNum()), holding->visitablePos().toString());
		}
		const auto * core = expectAt<CGDwelling>({11, 16, 0});
		const auto * elite = expectAt<CGDwelling>({5, 15, 0});
		ASSERT_NE(core, nullptr);
		ASSERT_NE(elite, nullptr);
		ASSERT_EQ(core->creatures.size(), 1u);
		ASSERT_EQ(elite->creatures.size(), 1u);
		ASSERT_FALSE(core->creatures.front().second.empty());
		ASSERT_FALSE(elite->creatures.front().second.empty());
		const auto coreCategory = gameState()->getCreatureCategory(core->creatures.front().second.front());
		const auto eliteCategory = gameState()->getCreatureCategory(elite->creatures.front().second.front());
		ASSERT_TRUE(coreCategory);
		ASSERT_TRUE(eliteCategory);
		ASSERT_EQ(coreCategory->category, newHorizonsCreatures::CreatureCategory::CORE);
		ASSERT_EQ(eliteCategory->category, newHorizonsCreatures::CreatureCategory::ELITE);
		ASSERT_EQ(map.events.size(), 1u);
		ASSERT_EQ(map.events.front().resources[GameResID::GOLD], 50000);
		ASSERT_TRUE(map.events.front().occursToday(1));
		const auto * outside = expectAt<CGMine>({24, 19, 0});
		ASSERT_NE(outside, nullptr);
		ASSERT_EQ(outside->getOwner(), PlayerColor(0));
		ASSERT_EQ(map.governorJurisdictionTown(outside->visitablePos()), ObjectInstanceID::NONE);
		ASSERT_FALSE(newHorizonsGovernors::projectQuote(*town, newHorizonsGovernors::ProjectType::MINE, outside->id));
		ASSERT_GE(newHorizonsGovernors::candidates(*town).size(), 2u);
		RecordProperty("townEntrance", town->visitablePos().toString());
		RecordProperty("outsideHolding", outside->visitablePos().toString());
		RecordProperty("mapBytes", fs::file_size(output));
	}
};
}

TEST_F(GovernorProjectFixtureExportTest, ExportPlayableGovernorScenario)
{
	const auto * enabled = std::getenv("NH_EXPORT_GOVERNOR_PROJECT_FIXTURE");
	if(!enabled || std::string(enabled) != "1")
		GTEST_SKIP() << "Explicit private map export requires NH_EXPORT_GOVERNOR_PROJECT_FIXTURE=1";
	const auto * directory = std::getenv("NH_GOVERNOR_PROJECT_FIXTURE_DIR");
	ASSERT_NE(directory, nullptr);
	const fs::path folder(directory);
	ASSERT_TRUE(folder.is_absolute());
	ASSERT_TRUE(fs::is_directory(folder));
	for(auto path = folder; !path.empty(); path = path.parent_path())
	{
		ASSERT_FALSE(fs::is_symlink(fs::symlink_status(path)));
		if(path == path.root_path())
			break;
	}
	const auto output = folder / "NHGovernorProjectsBeta14.vmap";
	ASSERT_FALSE(fs::exists(output));
	const CreatureID gremlin(CreatureID::decode("core:gremlin"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).name("NH Governors and Projects Beta 14")
		.description("Deterministic Governor playtest. Solmyr starts visiting the western Tower. Click its portrait to appoint him, and use Shift+J on the adventure map to inspect claims. Project work advances anywhere inside his town's claim at dawn. Administrative XP requires town residence. The western town governs the Ore Pit, Guardhouse and Basilisk Pit. The owned eastern Ore Pit is outside every district. Neela can capture the unguarded hostile Castle southeast. A day-one grant funds projects. This scenario uses shorter project rates for playtesting.")
		.playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
		.town({8, 10, 0}, FactionID::TOWER, PlayerColor(0)).townGarrison({})
		.town({18, 10, 0}, FactionID::CASTLE, PlayerColor(0)).townGarrison({})
		.town({29, 28, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({})
		.mine({8, 15, 0}, MapObjectSubID(2), PlayerColor(0))
		.dwelling({11, 16, 0}, MapObjectSubID(56), PlayerColor(0))
		.dwelling({5, 15, 0}, MapObjectSubID(0), PlayerColor(0))
		.mine({24, 19, 0}, MapObjectSubID(2), PlayerColor(0))
		.hero({10, 10, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PlayerColor(0))
			.heroExperience(0).heroGarrison({{gremlin, 20}}).heroSpells({})
			.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
		.hero({26, 28, 0}, HeroTypeID(HeroTypeID::decode("core:neela")), PlayerColor(0))
			.heroExperience(0).heroGarrison({{gremlin, 100}}).heroSpells({})
			.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}});
	MapServiceTinyH3M original(builder.build(), nullptr);
	EditorCallback authoring(nullptr);
	auto authored = original.loadMap(ResourcePath("NHGovernorProjectsBeta14"), &authoring);
	ASSERT_NE(authored, nullptr);
	authoring.setMap(authored.get());
	// The eastern margin of the Tower claim crosses both water and impassable rock.
	const auto setTerrain = [&authored](int x, int y, TerrainId terrain)
	{
		auto & tile = authored->getTile({x, y, 0});
		tile.terrainType = terrain;
		tile.terView = 0;
		tile.extTileFlags = 0;
	};
	for(int y = 13; y <= 16; ++y)
		for(int x = 13; x <= 16; ++x)
			setTerrain(x, y, ETerrainId::WATER);
	for(int y = 5; y <= 8; ++y)
		for(int x = 12; x <= 16; ++x)
			setTerrain(x, y, ETerrainId::ROCK);
	authored->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
	authored->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
	JsonNode rules;
	rules.Struct();
	// Authored markers prove VMAP transport wins over the TEST preset and installed defaults.
	for(const auto radius : {6, 8, 10, 12})
		rules["initialRadii"].Vector().emplace_back(radius);
	for(const auto work : {200, 400})
		rules["mineWork"].Vector().emplace_back(work);
	for(const auto work : {100, 100})
		rules["dwellingCoreWork"].Vector().emplace_back(work);
	rules["researchBaseWork"].Integer() = 200;
	rules["interregnumDays"].Integer() = 7;
	rules["aiAdministration"].Bool() = false;
	authored->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	authored->players.at(1).canHumanPlay = false;
	authored->players.at(1).canComputerPlay = true;
	CMapEvent funding;
	funding.name = "Governor scenario funds";
	funding.message.appendRawString("Governor test treasury: 50000 Gold, 100 Wood/Ore and 30 of each rare resource.");
	funding.players.insert(PlayerColor(0));
	funding.humanAffected = true;
	funding.firstOccurrence = 0;
	funding.resources[GameResID::GOLD] = 50000;
	for(const auto resource : {GameResID::WOOD, GameResID::ORE})
		funding.resources[resource] = 100;
	for(const auto resource : {GameResID::MERCURY, GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS})
		funding.resources[resource] = 30;
	authored->events.push_back(funding);
	std::erase_if(authored->allowedHeroes, [](HeroTypeID hero)
		{ return hero.toHeroType()->getModScope() == "vcmi-test"; });
	for(auto * town : authored->getObjects<CGTownInstance>())
		if(town->getOwner() == PlayerColor(0))
		{
			town->addBuilding(BuildingID::FORT);
			town->addBuilding(BuildingID::MAGES_GUILD_1);
			town->addBuilding(BuildingID::MARKETPLACE);
		}
	const auto towns = authored->getObjects<CGTownInstance>();
	const auto heroes = authored->getObjects<CGHeroInstance>();
	ASSERT_EQ(towns.size(), 3u);
	ASSERT_EQ(heroes.size(), 2u);
	heroes.front()->setAnchorPos(towns.front()->visitablePos() + heroes.front()->getVisitableOffset());
	CMapService writer;
	writer.saveMap(authored, boost::filesystem::path(output.string()));
	CZipLoader archive("", boost::filesystem::path(output.string()));
	for(const auto & resource : archive.getFilteredFiles([](const ResourcePath & path)
		{ return path.getType() == EResType::JSON; }))
	{
		const auto bytes = archive.load(resource)->readAll();
		assertGovernorFixtureShippingReferences(JsonNode(reinterpret_cast<const std::byte *>(bytes.first.get()),
			bytes.second, resource.getName()));
	}
	ASSERT_NO_FATAL_FAILURE(loadExported(output));
}
