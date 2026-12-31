/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../GameConstants.h"
#include "ObjectConfig.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

class CRmgTemplate;
class JsonNode;
class JsonSerializeFormat;

/// What the player wants more or less of on a random map. Every choice changes what the template asks for, never the
/// layout of its zones. The normal level of every option leaves the template as it is.
namespace rmg
{
class ZoneOptions;

enum class RichnessOption : si32
{
	MINES,
	MINES_NEAR_TOWN,
	MINE_GUARDS,
	TREASURE,
	RESOURCES,
	ARTIFACTS,
	SPELL_SCROLLS,
	PANDORA_BOXES,
	DWELLINGS,
	CREATURE_BANKS,
	TRAINING,
	BONUS_PLACES,
	SEER_HUTS
};

enum class RichnessLevel : si32
{
	NONE = -2,
	LOW = -1,
	NORMAL = 0,
	HIGH = 1,
	HIGHEST = 2
};

class DLL_LINKAGE MapRichness
{
public:
	/// One option as the player sees it. The names are the keys of texts, stored settings and saves.
	struct Row
	{
		RichnessOption option;
		std::string name;
		std::vector<std::pair<RichnessLevel, std::string>> levels;
	};
	using Zones = std::map<int, ZoneOptions>; ///< by the id of the zone in the template

	static const std::vector<Row> & rows();
	/// More mines, and close to the towns: the days before the first fight are few.
	static MapRichness forTournament();

	RichnessLevel get(RichnessOption option) const;
	/// Throws for a level that the option does not have.
	void set(RichnessOption option, RichnessLevel level);

	/// The zones of the template with the mines of these choices, and more treasure where that is chosen.
	/// `seed` is that of the map. It decides which mines are missing when there are few.
	Zones zonesOf(const CRmgTemplate & source, int seed = 0) const;
	/// How many troops guard a mine, in percent of the usual. A mine that is usually free stays free.
	int mineGuardPercent() const;
	/// The option that decides how often objects of this category are chosen as treasure, if any.
	static std::optional<RichnessOption> optionOf(ObjectConfig::EObjectCategory category);
	/// How often a treasure is of this kind, in percent of the usual. Below 100 the place of the missing ones stays empty.
	int chancePercent(RichnessOption option) const;

	/// Piles of treasure to place, in percent of what the zones ask for. More than usual is already in zonesOf(), because
	/// it needs open land. Less is not: a zone that asks for little is closed up, and its mines find no room.
	int placedTreasurePercent() const;

	bool operator==(const MapRichness & other) const = default;

	void serializeJson(JsonSerializeFormat & handler);

	template<typename Handler>
	void serialize(Handler & h)
	{
		// By name, so that a new option needs no new save format.
		std::map<std::string, std::string> named;
		if(h.saving)
			named = byName();
		h & named;
		if(!h.saving)
			readNames(named);
	}

private:
	std::map<RichnessOption, RichnessLevel> choices; ///< without the normal ones

	std::map<std::string, std::string> byName() const;
	void readNames(const std::map<std::string, std::string> & named);
};

/// What a template says about the choices: the level it starts with and the levels it allows.
/// An option it does not name is free.
class DLL_LINKAGE RichnessRules
{
	struct Rule
	{
		RichnessLevel usual = RichnessLevel::NORMAL;
		std::set<RichnessLevel> levels;
	};
	std::map<RichnessOption, Rule> rules;

public:
	bool allows(RichnessOption option, RichnessLevel level) const;
	/// `page` with the levels the template starts with.
	MapRichness usual(const MapRichness & page) const;
	/// `wanted` with the template's own level wherever it does not allow the wanted one.
	MapRichness limited(const MapRichness & wanted) const;

	JsonNode toJson() const;
	/// Names it does not know are logged and ignored.
	void fromJson(const JsonNode & source, const std::string & templateName);
};
}
