/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../GameConstants.h"
#include "CRmgTemplate.h"
#include "ObjectConfig.h"

#include <map>
#include <string>
#include <vector>

class JsonSerializeFormat;

/// What the player wants more or less of on a random map. Every choice changes what the template asks for, never the
/// layout of its zones. The normal level of every option leaves the template as it is.
namespace rmg
{
enum class RichnessOption : si32
{
	MINES,
	MINES_NEAR_TOWN,
	DWELLINGS,
	CREATURE_BANKS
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
	using Zones = std::map<TRmgTemplateZoneId, ZoneOptions>;

	static const std::vector<Row> & rows();
	/// More mines, and close to the towns: the days before the first fight are few.
	static MapRichness forTournament();

	RichnessLevel get(RichnessOption option) const;
	/// Throws for a level that the option does not have.
	void set(RichnessOption option, RichnessLevel level);

	/// The zones of the template with the mines of these choices.
	Zones zonesOf(const CRmgTemplate & source) const;
	/// The mines of a start zone stand around its town instead of all over the zone.
	bool gathersMines(ETemplateZoneType zone) const;
	/// Percent of the usual chance that a treasure of this kind is chosen. 0 removes the kind.
	int chancePercent(ObjectConfig::EObjectCategory category) const;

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
}
