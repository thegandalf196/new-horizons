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
		EXPECT_EQ(dwellings.chancePercent(Category::DWELLING), percent);
		EXPECT_EQ(dwellings.chancePercent(Category::CREATURE_BANK), 100);
		const auto banks = with({{RichnessOption::CREATURE_BANKS, level}});
		EXPECT_EQ(banks.chancePercent(Category::CREATURE_BANK), percent);
		EXPECT_EQ(banks.chancePercent(Category::DWELLING), 100);
		EXPECT_EQ(banks.chancePercent(Category::OTHER), 100);
	}
}

TEST(MapRichness, ChoicesSurviveSavesAndSettings)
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
TEST(MapRichness, OlderSavesReadAsNormal)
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
			EXPECT_EQ(zones.at(id).getMinesInfo(), zone->getMinesInfo()) << source->getName() << " " << id;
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
		for(const auto mines : {RichnessLevel::NORMAL, RichnessLevel::HIGH, RichnessLevel::HIGHEST})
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
