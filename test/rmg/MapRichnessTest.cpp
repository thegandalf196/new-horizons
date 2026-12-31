/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"

#include "../../lib/GameLibrary.h"
#include "../../lib/rmg/CMapGenOptions.h"
#include "../../lib/rmg/CRmgTemplateStorage.h"
#include "../../lib/rmg/MapRichness.h"
#include "../../lib/rmg/SealedLands.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/JsonDeserializer.h"
#include "../../lib/serializer/JsonSerializer.h"

namespace
{
using rmg::MapRichness;
using rmg::RichnessLevel;
using rmg::RichnessOption;
using Category = ObjectConfig::EObjectCategory;
using MineCounts = std::map<GameResID, ui16>;

const GameResID WOOD(EGameResID::WOOD);
const GameResID ORE(EGameResID::ORE);
const GameResID GOLD(EGameResID::GOLD);
const GameResID MERCURY(EGameResID::MERCURY);
const GameResID SULFUR(EGameResID::SULFUR);
const GameResID CRYSTAL(EGameResID::CRYSTAL);
const GameResID GEMS(EGameResID::GEMS);

const CRmgTemplate * templateNamed(const std::string & name)
{
	for(const auto * candidate : LIBRARY->tplh->getTemplates())
		if(candidate->getName() == name)
			return candidate;
	throw std::runtime_error("No template " + name);
}

MapRichness with(const std::vector<std::pair<RichnessOption, RichnessLevel>> & choices)
{
	MapRichness result;
	for(const auto & [option, level] : choices)
		result.set(option, level);
	return result;
}

MineCounts total(const MapRichness::Zones & zones)
{
	MineCounts result;
	for(const auto & [id, zone] : zones)
		for(const auto & [resource, count] : zone.getMinesInfo())
			if(count > 0)
				result[resource] += count;
	return result;
}

class MapRichnessTemplateTest : public vcmiTestData::OriginalDataTest {};
}

TEST(MapRichness, EveryOptionHasANormalLevelAndNamesOfItsOwn)
{
	std::set<std::string> names;
	for(const auto & row : MapRichness::rows())
	{
		EXPECT_TRUE(names.insert(row.name).second) << row.name;
		std::set<std::string> levels;
		bool normal = false;
		for(const auto & [level, name] : row.levels)
		{
			EXPECT_TRUE(levels.insert(name).second) << row.name << " " << name;
			normal |= level == RichnessLevel::NORMAL;
		}
		EXPECT_TRUE(normal) << row.name;
		EXPECT_TRUE(std::ranges::is_sorted(row.levels, {}, [](const auto & level) { return level.first; })) << row.name;
		EXPECT_EQ(MapRichness().get(row.option), RichnessLevel::NORMAL);
	}
}

TEST(MapRichness, ALevelTheOptionLacksIsRefused)
{
	MapRichness richness;
	EXPECT_THROW(richness.set(RichnessOption::MINES, RichnessLevel::NONE), std::invalid_argument);
	EXPECT_THROW(richness.set(RichnessOption::MINES_NEAR_TOWN, RichnessLevel::HIGHEST), std::invalid_argument);
	EXPECT_EQ(richness, MapRichness());
}

TEST(MapRichness, LevelsChangeTheChanceOfTheirOwnKindOnly)
{
	const std::vector<std::pair<RichnessLevel, int>> expected{
		{RichnessLevel::NONE, 0}, {RichnessLevel::LOW, 50}, {RichnessLevel::NORMAL, 100}, {RichnessLevel::HIGH, 300}};
	for(const auto & [level, percent] : expected)
	{
		const auto dwellings = with({{RichnessOption::DWELLINGS, level}});
		EXPECT_EQ(dwellings.chancePercent(RichnessOption::DWELLINGS), percent);
		EXPECT_EQ(dwellings.chancePercent(RichnessOption::CREATURE_BANKS), 100);
		const auto banks = with({{RichnessOption::CREATURE_BANKS, level}});
		EXPECT_EQ(banks.chancePercent(RichnessOption::CREATURE_BANKS), percent);
		EXPECT_EQ(banks.chancePercent(RichnessOption::DWELLINGS), 100);
		EXPECT_EQ(with({{RichnessOption::ARTIFACTS, level}}).chancePercent(RichnessOption::ARTIFACTS), std::min(percent, 200));
	}
}

TEST(MapRichness, KindsOfTreasureBelongToTheirOptions)
{
	EXPECT_EQ(MapRichness::optionOf(Category::DWELLING), RichnessOption::DWELLINGS);
	EXPECT_EQ(MapRichness::optionOf(Category::CREATURE_BANK), RichnessOption::CREATURE_BANKS);
	EXPECT_EQ(MapRichness::optionOf(Category::RANDOM_ARTIFACT), RichnessOption::ARTIFACTS);
	EXPECT_EQ(MapRichness::optionOf(Category::OTHER), std::nullopt) << "Taverns and Sanctuaries are not for these options";
	EXPECT_EQ(MapRichness::optionOf(Category::RESOURCE_GENERATOR), std::nullopt) << "mines are placed, not chosen as treasure";
}

TEST(MapRichness, ATemplateMayLimitTheLevelsAndSetItsOwn)
{
	JsonNode source;
	source["mines"]["default"].String() = "many";
	source["mines"]["levels"].Vector().emplace_back("normal");
	source["artifacts"]["levels"].Vector().emplace_back("none");
	source["artifacts"]["levels"].Vector().emplace_back("few");
	source["dwellings"]["default"].String() = "few";
	source["windmills"]["default"].String() = "many";
	source["seerHuts"]["default"].String() = "countless";
	rmg::RichnessRules read;
	read.fromJson(source, "test");
	rmg::RichnessRules again;
	again.fromJson(read.toJson(), "test");
	for(const auto & rules : {read, again})
	{
		EXPECT_TRUE(rules.allows(RichnessOption::MINES, RichnessLevel::HIGH)) << "the default is always allowed";
		EXPECT_TRUE(rules.allows(RichnessOption::MINES, RichnessLevel::NORMAL));
		EXPECT_FALSE(rules.allows(RichnessOption::MINES, RichnessLevel::HIGHEST));
		EXPECT_FALSE(rules.allows(RichnessOption::ARTIFACTS, RichnessLevel::NORMAL));
		EXPECT_TRUE(rules.allows(RichnessOption::DWELLINGS, RichnessLevel::HIGH)) << "no list allows all levels";
		EXPECT_TRUE(rules.allows(RichnessOption::CREATURE_BANKS, RichnessLevel::NONE)) << "not named, so free";
		EXPECT_EQ(rules.usual(MapRichness()), with({{RichnessOption::MINES, RichnessLevel::HIGH},
			{RichnessOption::ARTIFACTS, RichnessLevel::NONE}, {RichnessOption::DWELLINGS, RichnessLevel::LOW}}));
		EXPECT_EQ(rules.limited(with({{RichnessOption::MINES, RichnessLevel::HIGHEST}, {RichnessOption::ARTIFACTS, RichnessLevel::LOW},
				{RichnessOption::DWELLINGS, RichnessLevel::HIGH}, {RichnessOption::CREATURE_BANKS, RichnessLevel::NONE}})),
			with({{RichnessOption::MINES, RichnessLevel::HIGH}, {RichnessOption::ARTIFACTS, RichnessLevel::LOW},
				{RichnessOption::DWELLINGS, RichnessLevel::HIGH}, {RichnessOption::CREATURE_BANKS, RichnessLevel::NONE}}));
	}
	EXPECT_EQ(rmg::RichnessRules().usual(MapRichness::forTournament()), MapRichness::forTournament());
}

TEST(MapRichness, EveryLevelSurvivesASave)
{
	for(const auto & row : MapRichness::rows())
		for(const auto & [level, name] : row.levels)
		{
			auto richness = with({{row.option, level}});
			CMemorySerializer memory;
			memory.oser & richness;
			auto restored = MapRichness::forTournament();
			memory.iser & restored;
			EXPECT_EQ(restored, richness) << row.name << " " << name;
		}
}

/// The options of a map look up templates and roads, so these need the original data.
TEST_F(MapRichnessTemplateTest, ChoicesSurviveSavesAndSettings)
{
	const auto chosen = with({{RichnessOption::MINES, RichnessLevel::HIGHEST}, {RichnessOption::DWELLINGS, RichnessLevel::NONE},
		{RichnessOption::CREATURE_BANKS, RichnessLevel::LOW}});
	for(const auto & richness : {MapRichness(), MapRichness::forTournament(), chosen})
	{
		CMapGenOptions options;
		options.setRichness(richness);
		EXPECT_EQ(CMemorySerializer::deepCopy(options)->getRichness(), richness);

		JsonNode stored;
		JsonSerializer(nullptr, stored).serializeStruct("options", options);
		EXPECT_FALSE(stored["options"]["richness"].isNull()) << "missing means: older than the option";
		CMapGenOptions restored;
		restored.setRichness(MapRichness::forTournament());
		JsonDeserializer reader(nullptr, stored);
		reader.serializeStruct("options", restored);
		EXPECT_EQ(restored.getRichness(), richness);
	}
}

TEST(MapRichness, UnknownNamesInSettingsReadAsNormal)
{
	JsonNode stored;
	stored["richness"]["mines"].String() = "countless";
	stored["richness"]["windmills"].String() = "many";
	stored["richness"]["dwellings"].String() = "many";
	MapRichness richness;
	JsonDeserializer reader(nullptr, stored);
	reader.serializeStruct("richness", richness);
	EXPECT_EQ(richness, with({{RichnessOption::DWELLINGS, RichnessLevel::HIGH}}));
}

/// The format before the option: a save of a map as the template wants it loads, any other is not written.
TEST_F(MapRichnessTemplateTest, OlderSavesReadAsNormal)
{
	constexpr auto BEFORE = static_cast<ESerializationVersion>(static_cast<int32_t>(ESerializationVersion::NEW_HORIZONS_MAP_RICHNESS) - 1);
	CMapGenOptions options;
	CMemorySerializer memory;
	memory.oser.version = BEFORE;
	memory.iser.version = BEFORE;
	memory.oser & options;
	CMapGenOptions restored;
	restored.setRichness(MapRichness::forTournament());
	memory.iser & restored;
	EXPECT_EQ(restored.getRichness(), MapRichness());
	options.setRichness(MapRichness::forTournament());
	EXPECT_THROW(memory.oser & options, std::runtime_error);
}

TEST_F(MapRichnessTemplateTest, NormalLeavesEveryTemplateAsItIs)
{
	for(const auto * source : LIBRARY->tplh->getTemplates())
	{
		const auto zones = MapRichness().zonesOf(*source);
		ASSERT_EQ(zones.size(), source->getZones().size());
		for(const auto & [id, zone] : source->getZones())
		{
			EXPECT_EQ(zones.at(id).getMinesInfo(), zone->getMinesInfo()) << source->getName() << " " << id;
			EXPECT_TRUE(zones.at(id).getTreasureInfo() == zone->getTreasureInfo()) << source->getName() << " " << id;
			EXPECT_EQ(zones.at(id).getMaxTreasureValue(), zone->getMaxTreasureValue()) << source->getName() << " " << id;
		}
	}
}

TEST_F(MapRichnessTemplateTest, MoreMinesMultiplyWhatTheTemplateAsksFor)
{
	const auto & source = *templateNamed("Twin Vales");
	const auto normal = total(MapRichness().zonesOf(source));
	const auto many = total(with({{RichnessOption::MINES, RichnessLevel::HIGH}}).zonesOf(source));
	const auto abundant = total(with({{RichnessOption::MINES, RichnessLevel::HIGHEST}}).zonesOf(source));
	for(const auto & [resource, count] : normal)
	{
		EXPECT_EQ(many.at(resource), count * (resource == GOLD ? 1 : 2));
		EXPECT_EQ(abundant.at(resource), count * (resource == GOLD ? 2 : 3));
	}
}

TEST_F(MapRichnessTemplateTest, FewTakesHalfOfTheMinesButLeavesTheStartItsWoodAndOre)
{
	const auto few = with({{RichnessOption::MINES, RichnessLevel::LOW}});
	std::map<GameResID, int> maps;
	constexpr int SEEDS = 200;
	for(int seed = 0; seed < SEEDS; ++seed)
	{
		const auto zones = few.zonesOf(*templateNamed("Twin Vales"), seed);
		for(int id = 1; id <= 4; ++id)
			EXPECT_EQ(zones.at(id).getMinesInfo(), zones.at(id + 4).getMinesInfo()) << "both sides, seed " << seed;
		EXPECT_EQ(zones.at(1).getMinesInfo(), (MineCounts{{WOOD, 1}, {ORE, 1}}));
		EXPECT_EQ(zones.at(2).getMinesInfo().size(), 1);
		EXPECT_EQ(zones.at(3).getMinesInfo().size(), 1);
		EXPECT_EQ(zones.at(4).getMinesInfo(), (MineCounts{{GOLD, 1}}));
		for(const int id : {2, 3})
			for(const auto & [resource, count] : zones.at(id).getMinesInfo())
				++maps[resource];
		EXPECT_EQ(few.zonesOf(*templateNamed("Twin Vales"), seed).at(2).getMinesInfo(), zones.at(2).getMinesInfo());
	}
	for(const auto & resource : {MERCURY, SULFUR, CRYSTAL, GEMS})
	{
		EXPECT_GT(maps[resource], SEEDS / 3) << "no rare resource is favoured, " << resource.getNum();
		EXPECT_LT(maps[resource], SEEDS * 2 / 3);
	}
	for(const auto * source : LIBRARY->tplh->getTemplates())
	{
		const auto fewer = few.zonesOf(*source);
		for(const auto & [id, zone] : source->getZones())
		{
			const auto before = zone->getMinesInfo();
			const auto after = fewer.at(id).getMinesInfo();
			const bool start = zone->getType() == ETemplateZoneType::PLAYER_START || zone->getType() == ETemplateZoneType::CPU_START;
			for(const auto & [resource, count] : before)
			{
				const int left = after.contains(resource) ? after.at(resource) : 0;
				EXPECT_LE(left, count);
				EXPECT_TRUE(!start || count == 0 || left > 0 || (resource != WOOD && resource != ORE)) << source->getName() << " " << id;
			}
		}
	}
}

TEST(MapRichness, GuardsOfMinesFollowTheirLevel)
{
	for(const auto & [level, percent] : std::vector<std::pair<RichnessLevel, int>>{
		{RichnessLevel::NONE, 0}, {RichnessLevel::LOW, 50}, {RichnessLevel::NORMAL, 100}, {RichnessLevel::HIGH, 200}})
		EXPECT_EQ(with({{RichnessOption::MINE_GUARDS, level}}).mineGuardPercent(), percent);
}

TEST_F(MapRichnessTemplateTest, NearMovesMinesTowardTheTownAndAddsNone)
{
	const auto & source = *templateNamed("Twin Vales");
	const auto near = with({{RichnessOption::MINES_NEAR_TOWN, RichnessLevel::HIGH}}).zonesOf(source);
	EXPECT_EQ(total(near), total(MapRichness().zonesOf(source)));
	for(const int start : {1, 5})
	{
		EXPECT_EQ(near.at(start).getMinesInfo(), (MineCounts{{WOOD, 1}, {ORE, 1}, {MERCURY, 1}, {SULFUR, 1}, {CRYSTAL, 1}, {GEMS, 1}}));
		EXPECT_EQ(near.at(start + 1).getMinesInfo(), (MineCounts{{GOLD, 1}}));
		EXPECT_TRUE(near.at(start + 2).getMinesInfo().empty());
		EXPECT_TRUE(near.at(start + 3).getMinesInfo().empty());
	}
	const auto usual = MapRichness::forTournament().zonesOf(source);
	EXPECT_EQ(usual.at(1).getMinesInfo(), (MineCounts{{WOOD, 2}, {ORE, 2}, {MERCURY, 1}, {SULFUR, 1}, {CRYSTAL, 1}, {GEMS, 1}}));
	EXPECT_EQ(usual.at(2).getMinesInfo(), (MineCounts{{MERCURY, 1}, {SULFUR, 1}, {GOLD, 1}}));
}

TEST_F(MapRichnessTemplateTest, BothSidesOfASealedMapGetTheSameAtEveryLevel)
{
	for(const std::string name : {"Twin Vales", "Sundered Marches", "Long Watch"})
		for(const auto mines : {RichnessLevel::LOW, RichnessLevel::NORMAL, RichnessLevel::HIGH, RichnessLevel::HIGHEST})
			for(const auto near : {RichnessLevel::NORMAL, RichnessLevel::HIGH})
			{
				const auto richness = with({{RichnessOption::MINES, mines}, {RichnessOption::MINES_NEAR_TOWN, near}});
				const auto contents = rmg::SealedLands::contentsOf(*templateNamed(name), richness);
				ASSERT_EQ(contents.size(), 2);
				EXPECT_EQ(contents.begin()->second, contents.rbegin()->second) << name;
				const int half = static_cast<int>(templateNamed(name)->getZones().size() / 2);
				const auto zones = richness.zonesOf(*templateNamed(name));
				for(int id = 1; id <= half; ++id)
					EXPECT_EQ(zones.at(id).getMinesInfo(), zones.at(id + half).getMinesInfo()) << name << " " << id;
			}
}

TEST_F(MapRichnessTemplateTest, TreasureChangesHowManyPilesButNotTheirWorth)
{
	// Less treasure must not reach the zones: they would be closed up, without room for their mines.
	const std::vector<std::tuple<RichnessLevel, int, int>> expected{
		{RichnessLevel::NONE, 100, 0}, {RichnessLevel::LOW, 100, 60}, {RichnessLevel::NORMAL, 100, 100}, {RichnessLevel::HIGH, 150, 100}};
	const auto & source = *templateNamed("Twin Vales");
	for(const auto & [level, percent, placed] : expected)
	{
		const auto richness = with({{RichnessOption::TREASURE, level}});
		EXPECT_EQ(richness.placedTreasurePercent(), placed);
		const auto zones = richness.zonesOf(source);
		for(const auto & [id, zone] : source.getZones())
		{
			const auto before = zone->getTreasureInfo();
			const auto after = zones.at(id).getTreasureInfo();
			ASSERT_EQ(before.size(), after.size());
			for(size_t tier = 0; tier < before.size(); ++tier)
			{
				EXPECT_EQ(after[tier].min, before[tier].min);
				EXPECT_EQ(after[tier].max, before[tier].max);
				EXPECT_NEAR(after[tier].density, before[tier].density * percent / 100.0, 0.5);
			}
		}
	}
}

/// A mine that several start zones could claim stays, and each of them gets one: no side gains over another.
TEST_F(MapRichnessTemplateTest, NearNeverTakesAMineAwayFromAnyMap)
{
	const auto near = with({{RichnessOption::MINES_NEAR_TOWN, RichnessLevel::HIGH}});
	for(const auto * source : LIBRARY->tplh->getTemplates())
	{
		const auto before = total(MapRichness().zonesOf(*source));
		const auto after = total(near.zonesOf(*source));
		for(const auto & [resource, count] : before)
			EXPECT_GE(after.at(resource), count) << source->getName();
	}
}
