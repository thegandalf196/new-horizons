/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MapRichness.h"

#include "../serializer/JsonSerializeFormat.h"

#include <set>
#include <stdexcept>

namespace rmg
{
namespace
{
using Mines = std::map<TRmgTemplateZoneId, std::map<GameResID, ui16>>;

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
	static const std::vector<Row> ROWS{
		{RichnessOption::MINES, "mines", {{Level::NORMAL, "normal"}, {Level::HIGH, "many"}, {Level::HIGHEST, "abundant"}}},
		{RichnessOption::MINES_NEAR_TOWN, "minesNearTown", {{Level::NORMAL, "normal"}, {Level::HIGH, "near"}}},
		{RichnessOption::DWELLINGS, "dwellings", {{Level::NONE, "none"}, {Level::LOW, "few"}, {Level::NORMAL, "normal"}, {Level::HIGH, "many"}}},
		{RichnessOption::CREATURE_BANKS, "creatureBanks", {{Level::NONE, "none"}, {Level::LOW, "few"}, {Level::NORMAL, "normal"}, {Level::HIGH, "many"}}},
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

MapRichness::Zones MapRichness::zonesOf(const CRmgTemplate & source) const
{
	Mines mines;
	for(const auto & [id, zone] : source.getZones())
	{
		mines[id] = zone->getMinesInfo();
		for(auto & [resource, count] : mines.at(id))
			count = static_cast<ui16>(count * mineFactor(resource, get(RichnessOption::MINES)));
	}
	if(get(RichnessOption::MINES_NEAR_TOWN) == RichnessLevel::HIGH)
		MineGathering(source, mines).run();

	Zones result;
	for(const auto & [id, zone] : source.getZones())
		result.emplace(id, *zone).first->second.setMinesInfo(mines.at(id));
	return result;
}

bool MapRichness::gathersMines(ETemplateZoneType zone) const
{
	return get(RichnessOption::MINES_NEAR_TOWN) == RichnessLevel::HIGH
		&& (zone == ETemplateZoneType::PLAYER_START || zone == ETemplateZoneType::CPU_START);
}

int MapRichness::chancePercent(ObjectConfig::EObjectCategory category) const
{
	static const std::map<ObjectConfig::EObjectCategory, RichnessOption> OPTION_OF{
		{ObjectConfig::EObjectCategory::DWELLING, RichnessOption::DWELLINGS},
		{ObjectConfig::EObjectCategory::CREATURE_BANK, RichnessOption::CREATURE_BANKS},
	};
	const auto option = OPTION_OF.find(category);
	if(option == OPTION_OF.end())
		return 100;
	switch(get(option->second))
	{
		case RichnessLevel::NONE:
			return 0;
		case RichnessLevel::LOW:
			return 50;
		case RichnessLevel::HIGH:
			return 300;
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
}
