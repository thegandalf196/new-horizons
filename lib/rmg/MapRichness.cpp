/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MapRichness.h"

#include "CRmgTemplate.h"
#include "../CRandomGenerator.h"
#include "../json/JsonNode.h"
#include "../serializer/JsonSerializeFormat.h"

#include <vstd/RNG.h>

#include <stdexcept>

namespace rmg
{
namespace
{
using Mines = std::map<TRmgTemplateZoneId, std::map<GameResID, ui16>>;

constexpr int MANY_TREASURES_PERCENT = 150;

bool isStart(const ZoneOptions & zone)
{
	return zone.getType() == ETemplateZoneType::PLAYER_START || zone.getType() == ETemplateZoneType::CPU_START;
}

bool isRare(const GameResID & resource)
{
	return resource != GameResID(EGameResID::WOOD) && resource != GameResID(EGameResID::ORE) && resource != GameResID(EGameResID::GOLD);
}

int mineFactor(const GameResID & resource, RichnessLevel level)
{
	const bool gold = resource == GameResID(EGameResID::GOLD);
	switch(level)
	{
		case RichnessLevel::HIGH:
			return gold ? 1 : 2;
		case RichnessLevel::HIGHEST:
			return gold ? 2 : 3;
		default:
			return 1;
	}
}

/// Takes away half of the mines of a zone. A start zone keeps its first Wood and Ore mine. The seed of the map decides
/// which mines go, and zones that hold the same lose the same: neither side of a map is better off.
void halveMines(std::map<GameResID, ui16> & mines, bool start, int seed)
{
	auto mixed = static_cast<uint32_t>(seed);
	std::vector<GameResID> single;
	for(auto & [resource, count] : mines)
	{
		mixed = (mixed * 31 + static_cast<uint32_t>(resource.getNum())) * 31 + count;
		if(start && !isRare(resource) && resource != GameResID(EGameResID::GOLD))
		{
			count = static_cast<ui16>((count + 1) / 2);
			continue;
		}
		single.insert(single.end(), count, resource);
		count = 0;
	}
	CRandomGenerator random(static_cast<int>(mixed));
	RandomGeneratorUtil::randomShuffle(single, random);
	single.resize((single.size() + 1) / 2);
	for(const auto & resource : single)
		++mines.at(resource);
	std::erase_if(mines, [](const auto & entry) { return entry.second == 0; });
}

/// Brings mines closer to the start zones: one of each rare kind from the neighbours into the start zone, and the
/// nearest gold mine into a neighbour. A mine that several starts could claim is copied for each of them, not moved.
class MineGathering
{
	const CRmgTemplate & source;
	Mines & mines;
	std::map<TRmgTemplateZoneId, std::set<TRmgTemplateZoneId>> neighbours;

	bool startAt(TRmgTemplateZoneId zone) const
	{
		return isStart(*source.getZones().at(zone));
	}

	int count(TRmgTemplateZoneId zone, const GameResID & resource) const
	{
		const auto & here = mines.at(zone);
		const auto found = here.find(resource);
		return found == here.end() ? 0 : found->second;
	}

	int startsBeside(TRmgTemplateZoneId zone) const
	{
		return static_cast<int>(std::ranges::count_if(neighbours.at(zone), [this](const auto other) { return startAt(other); }));
	}

	int startsWithinTwo(TRmgTemplateZoneId zone) const
	{
		std::set<TRmgTemplateZoneId> found;
		for(const auto near : neighbours.at(zone))
		{
			found.insert(near);
			found.insert(neighbours.at(near).begin(), neighbours.at(near).end());
		}
		return static_cast<int>(std::ranges::count_if(found, [this](const auto other) { return startAt(other); }));
	}

	void bring(TRmgTemplateZoneId from, TRmgTemplateZoneId to, const GameResID & resource, bool shared)
	{
		++mines.at(to)[resource];
		if(!shared && --mines.at(from).at(resource) == 0)
			mines.at(from).erase(resource);
	}

	void bringRareMines(TRmgTemplateZoneId start)
	{
		for(const auto near : neighbours.at(start))
		{
			if(startAt(near))
				continue;
			const auto offered = mines.at(near);
			for(const auto & [resource, available] : offered)
				if(available > 0 && isRare(resource) && count(start, resource) == 0)
					bring(near, start, resource, startsBeside(near) > 1);
		}
	}

	void bringGold(TRmgTemplateZoneId start)
	{
		const GameResID gold(EGameResID::GOLD);
		const auto & beside = neighbours.at(start);
		if(count(start, gold) > 0 || std::ranges::any_of(beside, [&](const auto near) { return count(near, gold) > 0; }))
			return;
		for(const auto near : beside)
		{
			if(startAt(near))
				continue;
			for(const auto far : neighbours.at(near))
			{
				if(startAt(far) || count(far, gold) == 0)
					continue;
				bring(far, near, gold, startsWithinTwo(far) > 1);
				return;
			}
		}
	}

public:
	MineGathering(const CRmgTemplate & source, Mines & mines)
		: source(source)
		, mines(mines)
	{
		for(const auto & [id, zone] : source.getZones())
			neighbours[id];
		for(const auto & link : source.getConnectedZoneIds())
		{
			if(!link.needsPassage())
				continue;
			neighbours.at(link.getZoneA()).insert(link.getZoneB());
			neighbours.at(link.getZoneB()).insert(link.getZoneA());
		}
	}

	void run()
	{
		for(const auto & [id, zone] : source.getZones())
		{
			if(!isStart(*zone))
				continue;
			bringRareMines(id);
			bringGold(id);
		}
	}
};

const MapRichness::Row * rowOf(RichnessOption option)
{
	const auto & rows = MapRichness::rows();
	const auto found = std::ranges::find(rows, option, &MapRichness::Row::option);
	return found == rows.end() ? nullptr : &*found;
}
}

const std::vector<MapRichness::Row> & MapRichness::rows()
{
	using Level = RichnessLevel;
	using Option = RichnessOption;
	using Levels = std::vector<std::pair<Level, std::string>>;
	static const Levels NONE_TO_MANY{{Level::NONE, "none"}, {Level::LOW, "few"}, {Level::NORMAL, "normal"}, {Level::HIGH, "many"}};
	static const std::vector<Row> ROWS{
		{Option::MINES, "mines", {{Level::LOW, "few"}, {Level::NORMAL, "normal"}, {Level::HIGH, "many"}, {Level::HIGHEST, "abundant"}}},
		{Option::MINES_NEAR_TOWN, "minesNearTown", {{Level::NORMAL, "normal"}, {Level::HIGH, "near"}}},
		{Option::MINE_GUARDS, "mineGuards", {{Level::NONE, "none"}, {Level::LOW, "weak"}, {Level::NORMAL, "normal"}, {Level::HIGH, "strong"}}},
		{Option::TREASURE, "treasure", NONE_TO_MANY},
		{Option::RESOURCES, "resources", NONE_TO_MANY},
		{Option::ARTIFACTS, "artifacts", NONE_TO_MANY},
		{Option::SPELL_SCROLLS, "spellScrolls", NONE_TO_MANY},
		{Option::PANDORA_BOXES, "pandoraBoxes", NONE_TO_MANY},
		{Option::DWELLINGS, "dwellings", NONE_TO_MANY},
		{Option::CREATURE_BANKS, "creatureBanks", NONE_TO_MANY},
		{Option::TRAINING, "training", NONE_TO_MANY},
		{Option::BONUS_PLACES, "bonusPlaces", NONE_TO_MANY},
		{Option::SEER_HUTS, "seerHuts", NONE_TO_MANY},
	};
	return ROWS;
}

MapRichness MapRichness::forTournament()
{
	MapRichness result;
	result.set(RichnessOption::MINES, RichnessLevel::HIGH);
	result.set(RichnessOption::MINES_NEAR_TOWN, RichnessLevel::HIGH);
	return result;
}

RichnessLevel MapRichness::get(RichnessOption option) const
{
	const auto found = choices.find(option);
	return found == choices.end() ? RichnessLevel::NORMAL : found->second;
}

void MapRichness::set(RichnessOption option, RichnessLevel level)
{
	const auto * row = rowOf(option);
	if(!row || std::ranges::none_of(row->levels, [level](const auto & offered) { return offered.first == level; }))
		throw std::invalid_argument("A random map option has no such level");
	if(level == RichnessLevel::NORMAL)
		choices.erase(option);
	else
		choices[option] = level;
}

MapRichness::Zones MapRichness::zonesOf(const CRmgTemplate & source, int seed) const
{
	Mines mines;
	for(const auto & [id, zone] : source.getZones())
	{
		mines[id] = zone->getMinesInfo();
		for(auto & [resource, count] : mines.at(id))
			count = static_cast<ui16>(count * mineFactor(resource, get(RichnessOption::MINES)));
		if(get(RichnessOption::MINES) == RichnessLevel::LOW)
			halveMines(mines.at(id), isStart(*zone), seed);
	}
	if(get(RichnessOption::MINES_NEAR_TOWN) == RichnessLevel::HIGH)
		MineGathering(source, mines).run();

	Zones result;
	for(const auto & [id, zone] : source.getZones())
	{
		auto & wanted = result.emplace(id, *zone).first->second;
		wanted.setMinesInfo(mines.at(id));
		if(get(RichnessOption::TREASURE) != RichnessLevel::HIGH)
			continue;
		auto treasure = zone->getTreasureInfo();
		for(auto & tier : treasure)
			tier.density = static_cast<ui16>(std::min<int>((tier.density * MANY_TREASURES_PERCENT + 50) / 100, std::numeric_limits<ui16>::max()));
		wanted.setTreasureInfo(treasure);
	}
	return result;
}

int MapRichness::mineGuardPercent() const
{
	switch(get(RichnessOption::MINE_GUARDS))
	{
		case RichnessLevel::NONE:
			return 0;
		case RichnessLevel::LOW:
			return 50;
		case RichnessLevel::HIGH:
			return 200;
		default:
			return 100;
	}
}

std::optional<RichnessOption> MapRichness::optionOf(ObjectConfig::EObjectCategory category)
{
	using Category = ObjectConfig::EObjectCategory;
	switch(category)
	{
		case Category::RESOURCE:
			return RichnessOption::RESOURCES;
		case Category::RANDOM_ARTIFACT:
			return RichnessOption::ARTIFACTS;
		case Category::SPELL_SCROLL:
			return RichnessOption::SPELL_SCROLLS;
		case Category::PANDORAS_BOX:
			return RichnessOption::PANDORA_BOXES;
		case Category::DWELLING:
			return RichnessOption::DWELLINGS;
		case Category::CREATURE_BANK:
			return RichnessOption::CREATURE_BANKS;
		case Category::BONUS:
			return RichnessOption::BONUS_PLACES;
		case Category::SEER_HUT:
			return RichnessOption::SEER_HUTS;
		default:
			return std::nullopt;
	}
}

int MapRichness::chancePercent(RichnessOption option) const
{
	// Few of these fit on a map, so twice the chance would hardly show.
	const bool rare = option == RichnessOption::DWELLINGS || option == RichnessOption::CREATURE_BANKS;
	switch(get(option))
	{
		case RichnessLevel::NONE:
			return 0;
		case RichnessLevel::LOW:
			return 50;
		case RichnessLevel::HIGH:
			return rare ? 300 : 200;
		default:
			return 100;
	}
}

int MapRichness::placedTreasurePercent() const
{
	switch(get(RichnessOption::TREASURE))
	{
		case RichnessLevel::NONE:
			return 0;
		case RichnessLevel::LOW:
			return 60;
		default:
			return 100;
	}
}

std::map<std::string, std::string> MapRichness::byName() const
{
	std::map<std::string, std::string> result;
	for(const auto & row : rows())
		for(const auto & [level, name] : row.levels)
			if(level == get(row.option))
				result[row.name] = name;
	return result;
}

void MapRichness::readNames(const std::map<std::string, std::string> & named)
{
	choices.clear();
	for(const auto & row : rows())
	{
		const auto chosen = named.find(row.name);
		if(chosen == named.end())
			continue;
		for(const auto & [level, name] : row.levels)
			if(name == chosen->second)
				set(row.option, level);
	}
}

void MapRichness::serializeJson(JsonSerializeFormat & handler)
{
	auto named = byName();
	for(const auto & row : rows())
	{
		// Normal is written too: settings without a choice are older than the choice.
		auto & level = named[row.name];
		if(!handler.saving)
			level.clear();
		handler.serializeString(row.name, level);
	}
	if(!handler.saving)
		readNames(named);
}

bool RichnessRules::allows(RichnessOption option, RichnessLevel level) const
{
	const auto rule = rules.find(option);
	return rule == rules.end() || rule->second.levels.contains(level);
}

MapRichness RichnessRules::usual(const MapRichness & page) const
{
	auto result = page;
	for(const auto & [option, rule] : rules)
		result.set(option, rule.usual);
	return result;
}

MapRichness RichnessRules::limited(const MapRichness & wanted) const
{
	auto result = wanted;
	for(const auto & [option, rule] : rules)
		if(!rule.levels.contains(wanted.get(option)))
			result.set(option, rule.usual);
	return result;
}

JsonNode RichnessRules::toJson() const
{
	JsonNode result;
	for(const auto & [option, rule] : rules)
	{
		const auto * row = rowOf(option);
		auto & entry = result[row->name];
		for(const auto & [level, name] : row->levels)
		{
			if(level == rule.usual)
				entry["default"].String() = name;
			if(rule.levels.contains(level))
				entry["levels"].Vector().emplace_back(name);
		}
	}
	return result;
}

void RichnessRules::fromJson(const JsonNode & source, const std::string & templateName)
{
	rules.clear();
	for(const auto & [key, entry] : source.Struct())
	{
		const auto row = std::ranges::find(MapRichness::rows(), key, &MapRichness::Row::name);
		if(row == MapRichness::rows().end())
		{
			logGlobal->warn("Template %s names an unknown richness option %s", templateName, key);
			continue;
		}
		const auto levelNamed = [&](const std::string & name) -> std::optional<RichnessLevel>
		{
			for(const auto & [level, known] : row->levels)
				if(known == name)
					return level;
			logGlobal->warn("Template %s names an unknown level %s of %s", templateName, name, row->name);
			return std::nullopt;
		};
		Rule rule;
		for(const auto & name : entry["levels"].Vector())
			if(const auto level = levelNamed(name.String()))
				rule.levels.insert(*level);
		if(rule.levels.empty())
			for(const auto & [level, name] : row->levels)
				rule.levels.insert(level);
		std::optional<RichnessLevel> usual;
		if(!entry["default"].isNull())
			usual = levelNamed(entry["default"].String());
		if(!usual)
			usual = rule.levels.contains(RichnessLevel::NORMAL) ? RichnessLevel::NORMAL : *rule.levels.begin();
		rule.usual = *usual;
		rule.levels.insert(rule.usual);
		rules[row->option] = rule;
	}
}
}
