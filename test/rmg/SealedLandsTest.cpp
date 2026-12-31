/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../mock/GameHandlerTestServer.h"
#include "../SpellPointTestUtils.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/callback/EditorCallback.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/filesystem/CMemoryBuffer.h"
#include "../../lib/filesystem/CZipLoader.h"
#include "../../lib/filesystem/MinizipExtensions.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../../lib/mapObjectConstructors/CObjectClassesHandler.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapping/CMapEditManager.h"
#include "../../lib/mapping/CMapService.h"
#include "../../lib/mapping/MapFormatJson.h"
#include "../../lib/pathfinder/NewHorizonsProtectedMobility.h"
#include "../../lib/rmg/CMapGenOptions.h"
#include "../../lib/rmg/CMapGenerator.h"
#include "../../lib/rmg/CRmgTemplateStorage.h"
#include "../../lib/rmg/SealedLands.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/JsonDeserializer.h"
#include "../../lib/serializer/JsonSerializer.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/adventure/DimensionDoorEffect.h"
#include "../../server/CGameHandler.h"

#include <chrono>

namespace
{
using rmg::LandContents;
using rmg::LandFault;
using rmg::SealedLands;
using newHorizonsProtectedMobility::segmentClear;

const std::vector<std::pair<std::string, int>> OFFERED{
	{"Twin Vales", CMapHeader::MAP_SIZE_MIDDLE}, {"Twin Vales", CMapHeader::MAP_SIZE_LARGE},
	{"Sundered Marches", CMapHeader::MAP_SIZE_LARGE}, {"Sundered Marches", CMapHeader::MAP_SIZE_XLARGE},
	{"Long Watch", CMapHeader::MAP_SIZE_XLARGE}};

const CRmgTemplate * templateNamed(const std::string & name)
{
	for(const auto * candidate : LIBRARY->tplh->getTemplates())
		if(candidate->getName() == name)
			return candidate;
	return nullptr;
}

void setUp(CMapGenOptions & options, const std::string & name, int size, const rmg::MapRichness & richness = rmg::MapRichness::forTournament())
{
	options.setWidth(size);
	options.setHeight(size);
	options.setHumanOrCpuPlayerCount(2);
	options.setCompOnlyPlayerCount(0);
	options.setSealedLands(true);
	options.setRichness(richness);
	options.setMapTemplate(templateNamed(name));
}

struct Generated
{
	std::unique_ptr<EditorCallback> callback = std::make_unique<EditorCallback>(nullptr); ///< objects of the map ask it
	std::unique_ptr<CMap> map;
	int attempts = 0;
};

Generated generate(const std::string & name, int size, int seed, const rmg::MapRichness & richness = rmg::MapRichness::forTournament())
{
	CMapGenOptions options;
	setUp(options, name, size, richness);
	Generated result;
	CMapGenerator generator(options, result.callback.get(), seed);
	result.map = generator.generate();
	result.callback->setMap(result.map.get());
	result.attempts = generator.getAttempts();
	return result;
}

/// Everything a saved map holds, file by file: its terrain and each object with all its contents.
std::map<std::string, std::string> savedParts(Generated & made)
{
	CMemoryBuffer bytes;
	{
		CMapSaverJson saver(&bytes);
		saver.saveMap(made.map);
	}
	bytes.seek(0);
	const CZipLoader archive("", "_", std::make_shared<CProxyROIOApi>(&bytes));
	std::map<std::string, std::string> result;
	for(const auto & file : archive.getFilteredFiles([](const ResourcePath &) { return true; }))
	{
		const auto content = archive.load(file)->readAll();
		result[file.getName()] = std::string(reinterpret_cast<const char *>(content.first.get()), content.second);
	}
	result.erase("HEADER"); // names the time at which the map was made
	return result;
}

std::vector<int3> starts(const CMap & map)
{
	std::vector<int3> result;
	for(const auto * town : map.getObjects<CGTownInstance>())
		if(town->getOwner().isValidPlayer())
			result.push_back(town->visitablePos());
	return result;
}

/// The land on each side as a flying hero knows it: everything reached without crossing a barrier.
/// It is worked out from the finished map only, not from the zones of the generator.
std::vector<int> flownLands(const CMap & map)
{
	std::vector<int> land(map.width * map.height, -1);
	int next = 0;
	for(const auto & start : starts(map))
	{
		std::vector<int3> pending{start};
		land[start.y * map.width + start.x] = next;
		while(!pending.empty())
		{
			const auto tile = pending.back();
			pending.pop_back();
			for(const auto & direction : int3::getDirs())
			{
				const auto to = tile + direction;
				if(!map.isInTheMap(to) || land[to.y * map.width + to.x] >= 0 || !segmentClear(map.getProtectedAdventureMobilityTiles(), tile, to))
					continue;
				land[to.y * map.width + to.x] = next;
				pending.push_back(to);
			}
		}
		++next;
	}
	return land;
}

void expectSealed(const CMap & map)
{
	const auto towns = starts(map);
	ASSERT_EQ(towns.size(), 2);
	EXPECT_TRUE(rmg::sealedApart(map, towns[0], towns[1]));
	EXPECT_TRUE(rmg::sealedApart(map, towns[1], towns[0]));
	EXPECT_EQ(map.levels(), 1);
	const auto land = flownLands(map);
	std::array<int, 2> area{};
	for(const int side : land)
		if(side >= 0)
			++area[side];
	EXPECT_GT(area[0], map.width * map.height / 4);
	EXPECT_GT(area[1], map.width * map.height / 4);

	// Every Dimension Door, from every tile of one land to every tile of the other within its reach.
	constexpr int REACH = 10;
	const auto & barriers = map.getProtectedAdventureMobilityTiles();
	for(int y = 0; y < map.height; ++y)
		for(int x = 0; x < map.width; ++x)
		{
			ASSERT_FALSE(map.getTile(int3(x, y, 0)).isWater());
			if(land[y * map.width + x] != 0)
				continue;
			for(int toY = std::max(0, y - REACH); toY <= std::min(map.height - 1, y + REACH); ++toY)
				for(int toX = std::max(0, x - REACH); toX <= std::min(map.width - 1, x + REACH); ++toX)
					if(land[toY * map.width + toX] == 1)
						ASSERT_FALSE(segmentClear(barriers, int3(x, y, 0), int3(toX, toY, 0)))
							<< x << "," << y << " to " << toX << "," << toY;
		}
	for(const auto * object : map.getObjects())
		EXPECT_TRUE(object->ID != Obj::OBELISK && object->ID != Obj::PRISON && object->ID != Obj::CARTOGRAPHER)
			<< object->getObjectNameTextID();
}

/// The choices of a survey that is run by hand.
rmg::MapRichness surveyedRichness()
{
	const char * chosen = std::getenv("NH_SEALED_LANDS_RICHNESS");
	if(!chosen)
		return rmg::MapRichness::forTournament();
	const std::string text(chosen);
	JsonNode stored;
	stored["richness"] = JsonNode(text.data(), text.size(), "NH_SEALED_LANDS_RICHNESS");
	rmg::MapRichness result;
	JsonDeserializer reader(nullptr, stored);
	reader.serializeStruct("richness", result);
	return result;
}

class SealedLandsGeneratorTest : public vcmiTestData::OriginalDataTest {};

/// Two lands of plain grass, 8 x 10 tiles each, side by side.
class SealedLandsCheckTest : public vcmiTestData::OriginalDataTest
{
protected:
	static constexpr int WIDTH = 16;
	static constexpr int HEIGHT = 10;
	std::unique_ptr<CMap> map;
	std::unique_ptr<SealedLands> lands;

	void SetUp() override
	{
		map = std::make_unique<CMap>(nullptr);
		map->width = WIDTH;
		map->height = HEIGHT;
		map->mapLayers = {MapLayerId::SURFACE};
		map->initTerrain();
		std::vector<rmg::LandId> landOf;
		for(int y = 0; y < HEIGHT; ++y)
			for(int x = 0; x < WIDTH; ++x)
			{
				map->getTile(int3(x, y, 0)).terrainType = TerrainId::GRASS;
				landOf.push_back(x < WIDTH / 2 ? 0 : 1);
			}
		LandContents promised;
		promised.towns = 1;
		promised.mines[GameResID::ORE] = 1;
		lands = std::make_unique<SealedLands>(int3(WIDTH, HEIGHT, 1), landOf, std::map<rmg::LandId, LandContents>{{0, promised}, {1, promised}});
		map->setProtectedAdventureMobilityTiles(lands->borderTiles());
	}

	void wall()
	{
		for(int y = 0; y < HEIGHT; ++y)
			map->getTile(int3(WIDTH / 2, y, 0)).terrainType = TerrainId::ROCK;
	}

	std::shared_ptr<CGObjectInstance> add(MapObjectID type, MapObjectSubID subtype, const int3 & anchor, PlayerColor owner = PlayerColor::NEUTRAL)
	{
		const auto handler = LIBRARY->objtypeh->getHandlerFor(type, subtype);
		auto object = handler->create(nullptr, handler->getTemplates(TerrainId::GRASS).front());
		object->setOwner(owner);
		object->setAnchorPos(anchor);
		if(auto mine = std::dynamic_pointer_cast<CGMine>(object))
			mine->producedResource = GameResID(subtype.getNum()); // the generator sets it as well
		map->getEditManager()->insertObject(object);
		return object;
	}

	void settle()
	{
		add(Obj::TOWN, FactionID::CASTLE, {5, 3, 0}, PlayerColor(0));
		add(Obj::TOWN, FactionID::CASTLE, {14, 3, 0}, PlayerColor(1));
		add(Obj::MINE, GameResID::ORE, {3, 8, 0});
		add(Obj::MINE, GameResID::ORE, {12, 8, 0});
	}

	std::optional<LandFault::Kind> fault() const
	{
		const auto found = lands->findFault(*map);
		return found ? std::optional(found->kind) : std::nullopt;
	}
};
}

TEST_F(SealedLandsGeneratorTest, TheTemplatesGiveBothSidesTheSameRules)
{
	std::set<std::string> found;
	for(const auto * candidate : LIBRARY->tplh->getTemplates())
	{
		if(!candidate->hasSealedLands())
			continue;
		found.insert(candidate->getName());
		EXPECT_NO_THROW(SealedLands::validateTemplate(*candidate)) << candidate->getName();
		const auto contents = SealedLands::contentsOf(*candidate);
		ASSERT_EQ(contents.size(), 2);
		EXPECT_EQ(contents.begin()->second, contents.rbegin()->second) << candidate->getName();
		EXPECT_GE(contents.begin()->second.towns, 2);
		EXPECT_EQ(contents.begin()->second.mines.size(), 7) << "every resource has a mine on each side";
	}
	EXPECT_EQ(found, (std::set<std::string>{"Twin Vales", "Sundered Marches", "Long Watch"}));
}

TEST_F(SealedLandsGeneratorTest, OrdinaryMapsNeverGetSuchATemplateAndTheOptionNoOther)
{
	for(const int size : {CMapHeader::MAP_SIZE_SMALL, CMapHeader::MAP_SIZE_MIDDLE, CMapHeader::MAP_SIZE_LARGE, CMapHeader::MAP_SIZE_XLARGE})
		for(const int levels : {1, 2})
			for(const bool sealed : {false, true})
			{
				CMapGenOptions options;
				options.setWidth(size);
				options.setHeight(size);
				options.setLevels(levels);
				options.setHumanOrCpuPlayerCount(2);
				options.setCompOnlyPlayerCount(0);
				options.setSealedLands(sealed);
				const auto possible = options.getPossibleTemplates();
				EXPECT_EQ(possible.empty(), sealed && size == CMapHeader::MAP_SIZE_SMALL) << size;
				for(const auto * candidate : possible)
					EXPECT_EQ(candidate->hasSealedLands(), sealed) << candidate->getName();
			}
}

TEST_F(SealedLandsGeneratorTest, TheOptionAndTheTemplateAgreeAndSurviveStorage)
{
	CMapGenOptions options;
	options.setWidth(CMapHeader::MAP_SIZE_MIDDLE);
	options.setHeight(CMapHeader::MAP_SIZE_MIDDLE);
	options.setLevels(2);
	options.setMapTemplate(templateNamed("Twin Vales"));
	EXPECT_TRUE(options.hasSealedLands());
	EXPECT_EQ(options.getLevels(), 1);

	const auto copy = CMemorySerializer::deepCopy(options);
	EXPECT_TRUE(copy->hasSealedLands());
	EXPECT_EQ(copy->getMapTemplate(), options.getMapTemplate());

	JsonNode stored;
	JsonSerializer(nullptr, stored).serializeStruct("options", options);
	CMapGenOptions restored;
	JsonDeserializer reader(nullptr, stored);
	reader.serializeStruct("options", restored);
	EXPECT_TRUE(restored.hasSealedLands());
	EXPECT_EQ(restored.getMapTemplate(), options.getMapTemplate());

	options.setSealedLands(false);
	EXPECT_EQ(options.getMapTemplate(), nullptr);
	EXPECT_FALSE(options.hasSealedLands());
}

/// The format before the option: a save of an ordinary map loads, and a map without contact is not written.
TEST_F(SealedLandsGeneratorTest, OlderSavesReadAsMapsWithContact)
{
	constexpr auto BEFORE = static_cast<ESerializationVersion>(static_cast<int32_t>(ESerializationVersion::NEW_HORIZONS_SEALED_LANDS) - 1);
	CMapGenOptions options;
	CMemorySerializer memory;
	memory.oser.version = BEFORE;
	memory.iser.version = BEFORE;
	memory.oser & options;
	CMapGenOptions restored;
	memory.iser & restored;
	EXPECT_FALSE(restored.hasSealedLands());
	options.setSealedLands(true);
	EXPECT_THROW(memory.oser & options, std::runtime_error);
}

TEST_F(SealedLandsGeneratorTest, TemplatesThatCannotBeSealedAreRefused)
{
	EXPECT_NO_THROW(SealedLands::validateTemplate(*templateNamed("Twin Vales")));
	for(const auto * candidate : LIBRARY->tplh->getTemplates())
		if(!candidate->hasSealedLands())
			EXPECT_THROW(SealedLands::validateTemplate(*candidate), std::runtime_error) << candidate->getName();
}

/// Whole maps, from the options to the finished map, checked without the generator's own knowledge of its zones.
TEST_F(SealedLandsGeneratorTest, EveryTemplateMakesTwoLandsThatNothingJoins)
{
	for(const auto & [name, size] : OFFERED)
	{
		SCOPED_TRACE(name + " " + std::to_string(size));
		const auto made = generate(name, size, 4711 + size);
		ASSERT_NE(made.map, nullptr);
		expectSealed(*made.map);
	}
}

TEST_F(SealedLandsGeneratorTest, TheSameSeedMakesTheSameMap)
{
	auto first = generate("Twin Vales", CMapHeader::MAP_SIZE_MIDDLE, 99);
	auto second = generate("Twin Vales", CMapHeader::MAP_SIZE_MIDDLE, 99);
	EXPECT_EQ(first.attempts, second.attempts);
	const auto parts = savedParts(first);
	ASSERT_TRUE(parts.contains("OBJECTS"));
	EXPECT_GT(parts.at("OBJECTS").size(), 1000);
	EXPECT_TRUE(parts == savedParts(second)) << "an object or a tile differs";
	auto other = generate("Twin Vales", CMapHeader::MAP_SIZE_MIDDLE, 100);
	EXPECT_FALSE(parts == savedParts(other));
	EXPECT_EQ(first.map->getProtectedAdventureMobilityTiles(), second.map->getProtectedAdventureMobilityTiles());
}

/// Kinds the player does not want leave their places empty. Before, a map without artifacts and banks had dozens of
/// Black Markets instead.
TEST_F(SealedLandsGeneratorTest, KindsSetToNoneAreMissingAndNothingTakesTheirPlace)
{
	rmg::MapRichness none;
	for(const auto & row : rmg::MapRichness::rows())
		if(row.levels.front().first == rmg::RichnessLevel::NONE && row.option != rmg::RichnessOption::TREASURE && row.option != rmg::RichnessOption::RESOURCES)
			none.set(row.option, rmg::RichnessLevel::NONE);
	const auto made = generate("Twin Vales", CMapHeader::MAP_SIZE_LARGE, 4711, none);
	std::map<int, int> count;
	for(const auto * object : made.map->getObjects())
		++count[object->ID.getNum()];
	for(const auto kind : {Obj::CREATURE_GENERATOR1, Obj::CREATURE_GENERATOR4, Obj::CREATURE_BANK, Obj::CRYPT, Obj::DRAGON_UTOPIA,
		Obj::RANDOM_TREASURE_ART, Obj::RANDOM_MINOR_ART, Obj::RANDOM_MAJOR_ART, Obj::RANDOM_RELIC_ART, Obj::SPELL_SCROLL, Obj::PANDORAS_BOX,
		Obj::SEER_HUT, Obj::ARENA, Obj::SCHOOL_OF_MAGIC, Obj::SCHOOL_OF_WAR, Obj::LEARNING_STONE, Obj::TREE_OF_KNOWLEDGE, Obj::WITCH_HUT,
		Obj::SCHOLAR, Obj::TEMPLE, Obj::STABLES})
		EXPECT_EQ(count[kind], 0) << "object kind " << kind;
	EXPECT_LE(count[Obj::BLACK_MARKET], 8);
	EXPECT_GT(count[Obj::TREASURE_CHEST], 20);
	EXPECT_EQ(count[Obj::MINE], 14) << "mines of the template";
}

/// The seed decides which mines are missing, and both sides miss the same.
TEST_F(SealedLandsGeneratorTest, FewMinesAreTheSameForBothSidesAndTheSameSeed)
{
	rmg::MapRichness few;
	few.set(rmg::RichnessOption::MINES, rmg::RichnessLevel::LOW);
	auto first = generate("Twin Vales", CMapHeader::MAP_SIZE_MIDDLE, 99, few);
	auto second = generate("Twin Vales", CMapHeader::MAP_SIZE_MIDDLE, 99, few);
	EXPECT_TRUE(savedParts(first) == savedParts(second)) << "an object or a tile differs";
	std::map<GameResID, int> mines;
	for(const auto * object : first.map->getObjects())
		if(const auto * mine = dynamic_cast<const CGMine *>(object))
			++mines[mine->producedResource];
	EXPECT_EQ(mines.size(), 5) << "Wood, Ore, Gold and two rare resources";
	for(const auto & [resource, count] : mines)
		EXPECT_EQ(count, 2) << "one for each side, resource " << resource.getNum();
}

TEST_F(SealedLandsGeneratorTest, ResourcesOrTreasureSetToNoneAreMissing)
{
	const auto count = [](rmg::RichnessOption option)
	{
		rmg::MapRichness none;
		none.set(option, rmg::RichnessLevel::NONE);
		const auto made = generate("Twin Vales", CMapHeader::MAP_SIZE_LARGE, 4711, none);
		std::map<int, int> result;
		for(const auto * object : made.map->getObjects())
			++result[object->ID.getNum()];
		return result;
	};
	auto withoutResources = count(rmg::RichnessOption::RESOURCES);
	for(const auto kind : {Obj::TREASURE_CHEST, Obj::CAMPFIRE, Obj::WINDMILL, Obj::RANDOM_RESOURCE})
		EXPECT_EQ(withoutResources[kind], 0) << "object kind " << kind;
	EXPECT_GT(withoutResources[Obj::RANDOM_MINOR_ART], 5);
	auto withoutTreasure = count(rmg::RichnessOption::TREASURE);
	for(const auto kind : {Obj::TREASURE_CHEST, Obj::CAMPFIRE, Obj::RANDOM_MINOR_ART, Obj::CREATURE_BANK, Obj::CREATURE_GENERATOR1, Obj::TEMPLE})
		EXPECT_EQ(withoutTreasure[kind], 0) << "object kind " << kind;
	EXPECT_EQ(withoutTreasure[Obj::MINE], 14) << "mines of the template";
}

/// The land of a zone without treasure stays open. Closed up, this template kept none of its mines.
TEST_F(SealedLandsGeneratorTest, NoTreasureLeavesRoomForTheMines)
{
	CMapGenOptions options;
	options.setWidth(CMapHeader::MAP_SIZE_LARGE);
	options.setHeight(CMapHeader::MAP_SIZE_LARGE);
	options.setLevels(1);
	const auto * source = templateNamed("Jebus Cross");
	options.setHumanOrCpuPlayerCount(*source->getPlayers().getNumbers().begin());
	options.setCompOnlyPlayerCount(0);
	rmg::MapRichness none;
	none.set(rmg::RichnessOption::TREASURE, rmg::RichnessLevel::NONE);
	options.setRichness(none);
	options.setMapTemplate(source);
	int promised = 0;
	for(const auto & [id, zone] : none.zonesOf(*source))
		for(const auto & [resource, count] : zone.getMinesInfo())
			promised += count;
	EditorCallback callback(nullptr);
	CMapGenerator generator(options, &callback, 7919);
	const auto map = generator.generate();
	int mines = 0;
	int chests = 0;
	for(const auto * object : map->getObjects())
	{
		mines += object->ID == Obj::MINE ? 1 : 0;
		chests += object->ID == Obj::TREASURE_CHEST ? 1 : 0;
	}
	EXPECT_EQ(mines, promised);
	EXPECT_EQ(chests, 0);
}

/// The same seed makes the same map, so the guards can be compared one by one.
TEST_F(SealedLandsGeneratorTest, WeakAndStrongMineGuardsAreTheSameTroopsInOtherNumbers)
{
	const auto guards = [](rmg::RichnessLevel level)
	{
		rmg::MapRichness richness;
		richness.set(rmg::RichnessOption::MINE_GUARDS, level);
		const auto made = generate("Twin Vales", CMapHeader::MAP_SIZE_LARGE, 4711, richness);
		std::map<int3, std::pair<int, int>> result;
		for(const auto * object : made.map->getObjects())
			if(const auto * guard = dynamic_cast<const CGCreature *>(object))
				result[guard->anchorPos()] = {guard->getCreatureID().getNum(), guard->getStackCount(SlotID(0))};
		return result;
	};
	const auto weak = guards(rmg::RichnessLevel::LOW);
	const auto normal = guards(rmg::RichnessLevel::NORMAL);
	const auto strong = guards(rmg::RichnessLevel::HIGH);
	ASSERT_EQ(weak.size(), normal.size());
	ASSERT_EQ(strong.size(), normal.size());
	int changed = 0;
	for(const auto & [place, guard] : normal)
	{
		ASSERT_TRUE(weak.contains(place) && strong.contains(place));
		EXPECT_EQ(weak.at(place).first, guard.first);
		EXPECT_EQ(strong.at(place).first, guard.first);
		if(strong.at(place).second == guard.second)
			continue;
		++changed;
		EXPECT_EQ(strong.at(place).second, guard.second * 2);
		EXPECT_EQ(weak.at(place).second, std::max(1, (guard.second + 1) / 2));
	}
	EXPECT_GE(changed, 2);
	EXPECT_LE(changed, 14) << "only the guards of mines change";
}

/// A zone holds one Temple, one Rally Flag and so on. "Many" has to allow a second one, or it changes nothing.
TEST_F(SealedLandsGeneratorTest, ManyBonusPlacesAreMoreThanTheUsualOnes)
{
	const auto count = [this](const rmg::MapRichness & richness)
	{
		const auto made = generate("Twin Vales", CMapHeader::MAP_SIZE_LARGE, 4711, richness);
		int result = 0;
		for(const auto * object : made.map->getObjects())
			for(const auto kind : {Obj::TEMPLE, Obj::RALLY_FLAG, Obj::IDOL_OF_FORTUNE, Obj::STABLES, Obj::MAGIC_WELL})
				result += object->ID == kind;
		return result;
	};
	rmg::MapRichness many;
	many.set(rmg::RichnessOption::BONUS_PLACES, rmg::RichnessLevel::HIGH);
	EXPECT_GT(count(many) * 10, count(rmg::MapRichness()) * 12);
}

TEST_F(SealedLandsGeneratorTest, ASavedMapKeepsItsBorder)
{
	auto made = generate("Twin Vales", CMapHeader::MAP_SIZE_MIDDLE, 7);
	CMemoryBuffer bytes;
	{
		CMapSaverJson saver(&bytes);
		saver.saveMap(made.map);
	}
	bytes.seek(0);
	CMapLoaderJson loader(&bytes);
	EditorCallback callback(nullptr);
	const auto restored = loader.loadMap(&callback);
	ASSERT_NE(restored, nullptr);
	EXPECT_EQ(restored->getProtectedAdventureMobilityTiles(), made.map->getProtectedAdventureMobilityTiles());
	expectSealed(*restored);
	ASSERT_EQ(restored->events.size(), 1) << "the message at the start of the match";
}

/// A real match on a generated map: the two spells work inside a land and are refused at its border.
TEST_F(SealedLandsGeneratorTest, FlyAndDimensionDoorStopAtTheBorder)
{
	auto state = std::make_shared<CGameState>();
	state->preInit(LIBRARY);
	StartInfo start;
	start.mode = EStartMode::NEW_GAME;
	start.difficulty = static_cast<ui8>(EMapDifficulty::EASY);
	start.mapGenOptions = std::make_shared<CMapGenOptions>();
	setUp(*start.mapGenOptions, "Twin Vales", CMapHeader::MAP_SIZE_MIDDLE);
	for(const auto & [color, player] : start.mapGenOptions->getPlayersSettings())
	{
		auto & settings = start.playerInfos[color];
		settings.color = color;
		settings.name = "Player";
		settings.castle = FactionID::RANDOM;
		settings.hero = HeroTypeID::RANDOM;
		settings.bonus = PlayerStartingBonus::GOLD;
	}
	ASSERT_EQ(start.playerInfos.size(), 2);
	GameRandomizer randomizer(*state);
	Load::ProgressAccumulator progress;
	const CMapService maps;
	state->init(&maps, &start, randomizer, progress, false);
	auto & map = state->getMap();
	const auto land = flownLands(map);
	const auto landAt = [&](const int3 & tile) { return land[tile.y * map.width + tile.x]; };

	auto heroes = map.getObjects<CGHeroInstance>();
	ASSERT_EQ(heroes.size(), 2);
	auto * hero = heroes.front();
	const int home = landAt(hero->visitablePos());
	ASSERT_GE(home, 0);
	auto & visible = state->getPlayerTeam(hero->getOwner())->fogOfWarMap;
	for(int y = 0; y < map.height; ++y)
		for(int x = 0; x < map.width; ++x)
			visible[int3(x, y, 0)] = 1;

	const auto isFree = [&](const int3 & tile)
	{
		const auto & ground = map.getTile(tile);
		return ground.entrableTerrain() && !ground.blocked() && !ground.visitable() && !map.isInTheMap(map.guardingCreaturePositions[tile]);
	};
	// A place near the border, a free one across it and a free one on the own side, both within reach of the spell.
	std::optional<int3> from, across, inside;
	for(int y = 1; y < map.height - 1 && !across; ++y)
		for(int x = 1; x < map.width - 1 && !across; ++x)
		{
			const int3 here(x, y, 0);
			if(landAt(here) != home || !isFree(here))
				continue;
			inside.reset();
			for(int dy = -6; dy <= 6; ++dy)
				for(int dx = -6; dx <= 6; ++dx)
				{
					const int3 there = here + int3(dx, dy, 0);
					if(!map.isInTheMap(there) || there == here || !isFree(there))
						continue;
					if(landAt(there) == 1 - home)
						across = there;
					else if(landAt(there) == home && segmentClear(map.getProtectedAdventureMobilityTiles(), here, there))
						inside = there;
				}
			from = here;
			if(!inside)
				across.reset();
		}
	ASSERT_TRUE(from && across && inside) << "no two free tiles face each other over the border";

	map.moveObject(hero->id, hero->convertFromVisitablePos(*from));
	hero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 10, ChangeValueMode::ABSOLUTE);
	const auto refresh = [&]
	{
		setTestSpellPointTotal(hero, 200);
		hero->setMovementPoints(2000);
	};
	GameHandlerTestServer server(state, hero->getOwner());
	CGameHandler handler(server, state);
	const auto cast = [&](const std::string & name, const int3 & target)
	{
		const SpellID spell(SpellID::decode(name));
		hero->addSpellToSpellbook(spell);
		AdventureSpellCastParameters parameters;
		parameters.caster = hero;
		parameters.pos = target;
		return spell.toSpell()->adventureCast(dynamic_cast<SpellCastEnvironment *>(handler.spellcastEnvironment()), parameters);
	};
	const auto * door = SpellID(SpellID::decode("core:dimensionDoor")).toSpell()->getAdventureMechanics().getEffectAs<DimensionDoorEffect>(hero);
	ASSERT_NE(door, nullptr);
	const auto fly = [&](const int3 & target)
	{
		return handler.moveHero(hero->id, hero->convertFromVisitablePos(target), EMovementMode::STANDARD, false, hero->getOwner(), EPathfindingLayer::AIR);
	};

	refresh();
	const auto mana = hero->getManaAvailable();
	EXPECT_FALSE(cast("core:dimensionDoor", *across));
	EXPECT_EQ(hero->visitablePos(), *from);
	EXPECT_EQ(hero->getManaAvailable(), mana);
	EXPECT_EQ(hero->movementPointsRemaining(), 2000);
	EXPECT_FALSE(door->isTargetInRange(&handler.gameInfo(), hero, *across));

	// Without the border the same door works, so nothing else refused it.
	const auto barriers = map.getProtectedAdventureMobilityTiles();
	map.setProtectedAdventureMobilityTiles({});
	EXPECT_TRUE(door->isTargetInRange(&handler.gameInfo(), hero, *across));
	map.setProtectedAdventureMobilityTiles(barriers);
	EXPECT_TRUE(cast("core:dimensionDoor", *inside));
	EXPECT_EQ(hero->visitablePos(), *inside);

	// A flying hero may hover over an obstacle, so the ground beside the border need not be free.
	const auto isFlownOver = [&](const int3 & tile)
	{
		const auto & ground = map.getTile(tile);
		return ground.entrableTerrain() && !ground.visitable() && !map.isInTheMap(map.guardingCreaturePositions[tile]);
	};
	const auto edge = std::ranges::find_if(barriers, [&](const int3 & tile)
	{
		return isFlownOver(tile) && std::ranges::any_of(int3::getDirs(), [&](const int3 & step) { return map.isInTheMap(tile + step) && landAt(tile + step) == home && isFlownOver(tile + step); });
	});
	ASSERT_NE(edge, barriers.end());
	const auto directions = int3::getDirs();
	const auto beside = std::ranges::find_if(directions, [&](const int3 & step) { return map.isInTheMap(*edge + step) && landAt(*edge + step) == home && isFlownOver(*edge + step); });
	hero->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_DAY, BonusType::FLYING_MOVEMENT, BonusSource::OTHER, 0, BonusSourceID()));
	map.moveObject(hero->id, hero->convertFromVisitablePos(*edge + *beside));
	hero->setMovementPoints(2000);
	EXPECT_FALSE(fly(*edge));
	EXPECT_EQ(hero->visitablePos(), *edge + *beside);
	EXPECT_EQ(hero->movementPointsRemaining(), 2000);

	map.setProtectedAdventureMobilityTiles({});
	EXPECT_TRUE(fly(*edge)) << "the same flight without the border";
}

/// Run by hand: how often a map is refused, and how long one takes.
/// NH_SEALED_LANDS_RICHNESS is a JSON object like {"mines":"many"}, without it the Tournament default counts.
/// NH_SEALED_LANDS_SEEDS sets the maps per template and size, NH_SEALED_LANDS_OUTPUT a folder that keeps them.
TEST_F(SealedLandsGeneratorTest, DISABLED_Survey)
{
	const char * wanted = std::getenv("NH_SEALED_LANDS_SEEDS");
	const char * folder = std::getenv("NH_SEALED_LANDS_OUTPUT");
	const int seeds = wanted ? std::atoi(wanted) : 40;
	const auto richness = surveyedRichness();
	for(const auto & [name, size] : OFFERED)
	{
		int again = 0, attempts = 0, most = 0, failed = 0;
		std::vector<double> seconds;
		for(int seed = 1; seed <= seeds; ++seed)
		{
			const auto begin = std::chrono::steady_clock::now();
			try
			{
				auto made = generate(name, size, seed * 7919 + size, richness);
				seconds.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count());
				again += made.attempts > 1;
				attempts += made.attempts;
				most = std::max(most, made.attempts);
				expectSealed(*made.map);
				if(folder)
					CMapService().saveMap(made.map, boost::filesystem::path(folder) / (name + "-" + std::to_string(size) + "-" + std::to_string(seed) + ".vmap"));
			}
			catch(const std::exception & e)
			{
				++failed;
				std::cout << "SURVEY failed " << name << " " << size << " seed " << seed << ": " << e.what() << std::endl;
			}
		}
		std::ranges::sort(seconds);
		if(seconds.empty())
			continue;
		std::cout << "SURVEY " << name << " " << size << ": maps " << seconds.size() << ", failed " << failed << ", made again " << again
			<< ", attempts " << attempts << ", most " << most << ", seconds median " << seconds[seconds.size() / 2] << ", longest " << seconds.back() << std::endl;
	}
}

/// Run by hand like the survey above, on the ordinary templates that make a map of 108 x 108 for two to four players.
TEST_F(SealedLandsGeneratorTest, DISABLED_OrdinarySurvey)
{
	const char * wanted = std::getenv("NH_SEALED_LANDS_SEEDS");
	const char * folder = std::getenv("NH_SEALED_LANDS_OUTPUT");
	const int seeds = wanted ? std::atoi(wanted) : 3;
	const auto richness = surveyedRichness();
	int made = 0;
	for(const auto * candidate : LIBRARY->tplh->getTemplates())
	{
		const int3 size(CMapHeader::MAP_SIZE_LARGE, CMapHeader::MAP_SIZE_LARGE, 1);
		if(candidate->hasSealedLands() || !candidate->matchesSize(size))
			continue;
		CMapGenOptions options;
		options.setWidth(size.x);
		options.setHeight(size.y);
		options.setLevels(1);
		options.setHumanOrCpuPlayerCount(*candidate->getPlayers().getNumbers().begin());
		options.setCompOnlyPlayerCount(0);
		options.setRichness(richness);
		options.setMapTemplate(candidate);
		size_t promised = 0;
		for(const auto & [id, zone] : richness.zonesOf(*candidate))
			for(const auto & [resource, count] : zone.getMinesInfo())
				promised += count;
		for(int seed = 1; seed <= seeds; ++seed)
		{
			const auto begin = std::chrono::steady_clock::now();
			try
			{
				EditorCallback callback(nullptr);
				CMapGenerator generator(options, &callback, seed * 7919);
				auto map = generator.generate();
				callback.setMap(map.get());
				++made;
				std::cout << "ORDINARY " << candidate->getName() << " seed " << seed << ": mines " << map->getObjects<CGMine>().size() << " of " << promised
					<< ", seconds " << std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() << std::endl;
				if(folder)
					CMapService().saveMap(map, boost::filesystem::path(folder) / ("ordinary-" + std::to_string(made) + ".vmap"));
			}
			catch(const std::exception & e)
			{
				std::cout << "ORDINARY failed " << candidate->getName() << " seed " << seed << ": " << e.what() << std::endl;
			}
		}
	}
	EXPECT_GT(made, 0);
}

TEST_F(SealedLandsCheckTest, AWalledBorderWithItsBarrierPasses)
{
	wall();
	settle();
	const auto found = lands->findFault(*map);
	EXPECT_FALSE(found) << found->details;
}

TEST_F(SealedLandsCheckTest, OneMissingBarrierTileIsAGap)
{
	wall();
	settle();
	auto barriers = map->getProtectedAdventureMobilityTiles();
	EXPECT_EQ(barriers.size(), 2 * HEIGHT);
	// Each border tile alone still closes its row. Both of one row open it.
	std::erase_if(barriers, [](const int3 & tile) { return tile.y == 2; });
	map->setProtectedAdventureMobilityTiles(barriers);
	EXPECT_EQ(fault(), LandFault::Kind::BORDER_GAP);
	EXPECT_FALSE(rmg::sealedApart(*map, {4, 5, 0}, {12, 5, 0}));
}

TEST_F(SealedLandsCheckTest, AnOpenBorderTileIsAWay)
{
	wall();
	settle();
	map->getTile(int3(WIDTH / 2, 5, 0)).terrainType = TerrainId::GRASS;
	EXPECT_EQ(fault(), LandFault::Kind::WALK) << "the barriers stop spells, not feet";
}

TEST_F(SealedLandsCheckTest, WaterIsRefused)
{
	wall();
	settle();
	map->getTile(int3(0, 5, 0)).terrainType = TerrainId::WATER;
	EXPECT_EQ(fault(), LandFault::Kind::WATER);
}

TEST_F(SealedLandsCheckTest, TeleportersMayJoinPlacesOfOneLandOnly)
{
	wall();
	settle();
	add(Obj::MONOLITH_TWO_WAY, 0, {1, 5, 0});
	add(Obj::MONOLITH_TWO_WAY, 0, {6, 5, 0});
	EXPECT_EQ(fault(), std::nullopt);
	add(Obj::MONOLITH_ONE_WAY_ENTRANCE, 0, {3, 5, 0});
	EXPECT_EQ(fault(), std::nullopt);
	add(Obj::MONOLITH_ONE_WAY_EXIT, 0, {11, 5, 0});
	EXPECT_EQ(fault(), LandFault::Kind::TELEPORT);
	EXPECT_FALSE(rmg::sealedApart(*map, {4, 5, 0}, {12, 5, 0}));
}

TEST_F(SealedLandsCheckTest, BothSidesNeedTheirTownsAndMines)
{
	wall();
	EXPECT_EQ(fault(), LandFault::Kind::NO_START);
	settle();
	EXPECT_EQ(fault(), std::nullopt);
	const auto mines = map->getObjects<CGMine>();
	ASSERT_EQ(mines.size(), 2);
	map->getEditManager()->removeObject(mines.back());
	EXPECT_EQ(fault(), LandFault::Kind::MISSING);
}

TEST_F(SealedLandsCheckTest, AMineItsOwnSideCannotReachIsAFault)
{
	wall();
	settle();
	for(int x = 0; x < WIDTH / 2; ++x)
		map->getTile(int3(x, 6, 0)).terrainType = TerrainId::ROCK;
	EXPECT_EQ(fault(), LandFault::Kind::CUT_OFF);
}
