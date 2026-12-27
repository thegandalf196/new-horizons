/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/callback/EditorCallback.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/hero/CHero.h"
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

void assertShippingReferences(const JsonNode & node)
{
	if(node.isString())
		EXPECT_EQ(node.String().find("vcmi-test"), std::string::npos);
	if(node.isStruct())
		for(const auto & [key, value] : node.Struct())
		{
			EXPECT_EQ(key.find("vcmi-test"), std::string::npos);
			assertShippingReferences(value);
		}
	if(node.isVector())
		for(const auto & value : node.Vector())
			assertShippingReferences(value);
}

class GovernorFixtureMapService final : public CMapService
{
	std::vector<uint8_t> bytes;
	MapListener & listener;
public:
	GovernorFixtureMapService(std::vector<uint8_t> data, MapListener & observer)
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

class GovernorResearchFixtureExportTest : public TinyMapGameTest
{
protected:
	std::unique_ptr<GovernorFixtureMapService> exportedService;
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
		exportedService = std::make_unique<GovernorFixtureMapService>(std::move(bytes), *this);
		StartInfo start;
		start.mapname = "NHGovernorResearchPoC";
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
		ASSERT_TRUE(newHorizonsGovernors::enabled(*gameState()));
		auto * town = expectAt<CGTownInstance>({8, 10, 0});
		ASSERT_NE(town, nullptr);
		ASSERT_EQ(town->getOwner(), PlayerColor(0));
		ASSERT_EQ(town->mageGuildLevel(), 1);
		ASSERT_TRUE(town->hasBuilt(BuildingID::FORT));
		const auto * governor = findHeroAt({10, 10, 0});
		ASSERT_NE(governor, nullptr);
		ASSERT_TRUE(newHorizonsGovernors::isInside(*town, *governor));
		ASSERT_FALSE(newHorizonsGovernors::canAppoint(*town, *governor));
		ASSERT_FALSE(newHorizonsGovernors::isServing(*town));
		const auto candidates = newHorizonsGovernors::candidates(*town);
		ASSERT_GE(candidates.size(), 2u);
		for(const auto spell : candidates)
			ASSERT_EQ(gameState()->getSpellLevel(spell), 1);
		ASSERT_TRUE(town->governorResearch.completed.empty());
		ASSERT_EQ(town->governorResearch.activeSpell, SpellID::NONE);
		RecordProperty("researchCandidateCount", candidates.size());
		RecordProperty("townEntrance", town->visitablePos().toString());
		RecordProperty("mapBytes", fs::file_size(output));
	}
};
}

TEST_F(GovernorResearchFixtureExportTest, ExportPlayableResearchScenario)
{
	const auto * enabled = std::getenv("NH_EXPORT_GOVERNOR_RESEARCH_FIXTURE");
	if(!enabled || std::string(enabled) != "1")
		GTEST_SKIP() << "Explicit private map export requires NH_EXPORT_GOVERNOR_RESEARCH_FIXTURE=1";
	const auto * directory = std::getenv("NH_GOVERNOR_RESEARCH_FIXTURE_DIR");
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
	const auto output = folder / "NHGovernorResearchPoC.vmap";
	ASSERT_FALSE(fs::exists(output));
	const CreatureID gremlin(CreatureID::decode("core:gremlin"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).name("NH Governor Research PoC Beta 13")
		.description("Local Beta 13 Governor research playtest. Select Easy for project funds. Solmyr starts beside an owned Tower with a Fort and Mage Guild I. Visit the town and appoint a Governor through Town Administration. Commission research from the Guild workbench. An appointed governor may receive a commission while away, but research, service XP and appointment income advance only when the governor visits or garrisons this town at dawn. A day outside town pauses work even inside the displayed district. Neela can visit to check researched-spell learning. Blue occupies an isolated corner.")
		.playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
		.town({8, 10, 0}, FactionID::TOWER, PlayerColor(0)).townGarrison({})
		.town({31, 31, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({})
		.hero({10, 10, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PlayerColor(0))
			.heroExperience(0).heroGarrison({{gremlin, 20}}).heroSpells({})
			.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
		.hero({10, 13, 0}, HeroTypeID(HeroTypeID::decode("core:neela")), PlayerColor(0))
			.heroExperience(0).heroGarrison({{gremlin, 5}}).heroSpells({})
			.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}});
	MapServiceTinyH3M original(builder.build(), nullptr);
	EditorCallback authoring(nullptr);
	auto authored = original.loadMap(ResourcePath("NHGovernorResearchPoC"), &authoring);
	ASSERT_NE(authored, nullptr);
	authoring.setMap(authored.get());
	JsonNode optIn;
	optIn.Bool() = true;
	authored->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, optIn);
	authored->players.at(1).canHumanPlay = false;
	authored->players.at(1).canComputerPlay = true;
	// Keep ordinary AI turns active while separating the UI route from invasions.
	for(int tile = 25; tile < 36; ++tile)
	{
		authored->getTile({25, tile, 0}).terrainType = ETerrainId::ROCK;
		authored->getTile({tile, 25, 0}).terrainType = ETerrainId::ROCK;
	}
	std::erase_if(authored->allowedHeroes, [](HeroTypeID hero)
		{ return hero.toHeroType()->getModScope() == "vcmi-test"; });
	for(auto * town : authored->getObjects<CGTownInstance>())
		if(town->getOwner() == PlayerColor(0))
		{
			town->addBuilding(BuildingID::FORT);
			town->addBuilding(BuildingID::MAGES_GUILD_1);
		}
	CMapService writer;
	writer.saveMap(authored, boost::filesystem::path(output.string()));
	CZipLoader archive("", boost::filesystem::path(output.string()));
	for(const auto & resource : archive.getFilteredFiles([](const ResourcePath & path)
		{ return path.getType() == EResType::JSON; }))
	{
		const auto bytes = archive.load(resource)->readAll();
		assertShippingReferences(JsonNode(reinterpret_cast<const std::byte *>(bytes.first.get()),
			bytes.second, resource.getName()));
	}
	ASSERT_NO_FATAL_FAILURE(loadExported(output));
}
