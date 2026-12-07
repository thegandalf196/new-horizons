/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectExpansion.h"
#include "GovernorFoundry.h"
#include "GovernorProjectBalance.h"
#include "CGTownInstance.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../json/JsonNode.h"
#include "../mapping/CMap.h"

namespace newHorizonsGovernors
{
namespace
{
struct ExpansionRules
{
	ProjectType type;
	const char * quoteKey;
	detail::ExpansionQuoteRow fallback;
};

// Provisional values: see the private proposal governor-projects-expansion-provisional.md.
constexpr ExpansionRules expansionRules[] = {
	{ProjectType::TAX_REFORM, "taxReformQuote", {1000, 3, 3, 400, 200, 5}},
	{ProjectType::PUBLIC_WORKS, "publicWorksQuote", {3000, 5, 5, 800, 0, 1}},
	{ProjectType::COMMODITY_EXCHANGE, "commodityExchangeQuote", {2500, 2, 2, 600, 0, 1}},
	{ProjectType::FORESTRY, "forestryQuote", {1000, 3, 3, 400, 200, 5}},
	{ProjectType::ARMORY_DRILLS, "armoryDrillsQuote", {1500, 3, 5, 400, 200, 3}},
	{ProjectType::OSSUARY_RITES, "ossuaryRitesQuote", {1500, 3, 3, 400, 200, 5}},
};

const ExpansionRules * rulesFor(ProjectType type)
{
	for(const auto & rules : expansionRules)
		if(rules.type == type)
			return &rules;
	return nullptr;
}
}

bool projectExpansionEnabled(const IGameInfoCallback & callback)
{
	const auto & marker = callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectExpansionVersion"];
	return projectTracksEnabled(callback) && marker.getType() == JsonNode::JsonType::DATA_INTEGER && marker.Integer() == 1;
}

bool expansionTrackType(ProjectType type)
{
	return rulesFor(type) != nullptr;
}

int expansionMaximumRank(const IGameInfoCallback & callback, ProjectType type)
{
	return expansionTrackType(type) && projectExpansionEnabled(callback)
		? detail::expansionQuoteRow(callback, type).maximumRank : 0;
}

int expansionMaximumRank(const JsonNode & rules, ProjectType type)
{
	const auto * entry = rulesFor(type);
	if(!entry)
		return 0;
	const auto & row = rules[entry->quoteKey];
	return row.isVector() && row.Vector().size() == 6 ? static_cast<int>(row.Vector().at(5).Integer()) : entry->fallback.maximumRank;
}

std::optional<ProjectQuote> expansionProjectQuote(const CGTownInstance & town, ProjectType type, SpellID spell)
{
	if(!projectExpansionEnabled(*town.cb) || !town.getOwner().isValidPlayer())
		return std::nullopt;
	if(type == ProjectType::SCRIPTORIUM)
		return detail::scriptoriumQuote(town, spell);
	if(spell != SpellID::NONE)
		return std::nullopt;
	switch(type)
	{
		case ProjectType::TAX_REFORM:
		case ProjectType::PUBLIC_WORKS:
		case ProjectType::COMMODITY_EXCHANGE:
			return detail::economicProjectQuote(town, type);
		case ProjectType::FORESTRY:
			return detail::forestryProjectQuote(town);
		case ProjectType::ARMORY_DRILLS:
		case ProjectType::OSSUARY_RITES:
			return detail::serviceProjectQuote(town, type);
		default:
			return std::nullopt;
	}
}

int activeExpansionRank(const CGTownInstance & town, ProjectType type)
{
	if(!town.cb || !projectExpansionEnabled(*town.cb) || !expansionTrackType(type) || !canWorkOnProject(town))
		return 0;
	return std::clamp(currentLevel(town, type), 0, expansionMaximumRank(*town.cb, type));
}

bool weeklyAllowanceType(ProjectType type)
{
	return type == ProjectType::PUBLIC_WORKS || type == ProjectType::ARMORY_DRILLS || type == ProjectType::OSSUARY_RITES;
}

int weeklyAllowanceCapacity(const IGameInfoCallback & callback, ProjectType type, int completedRank)
{
	return weeklyAllowanceCapacity(callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES), type, completedRank);
}

int weeklyAllowanceCapacity(const JsonNode & rules, ProjectType type, int completedRank)
{
	if(completedRank <= 0 || !weeklyAllowanceType(type))
		return 0;
	// The schema has already bounded these captured integers.
	const auto value = [&rules](const char * key, int fallback)
	{
		return rules[key].isNull() ? fallback : static_cast<int>(rules[key].Integer());
	};
	switch(type)
	{
		case ProjectType::PUBLIC_WORKS:
			return value("publicWorksOrdersPerWeek", 1);
		case ProjectType::ARMORY_DRILLS:
			return value("armoryDrillsPerWeek", 1);
		default:
			return completedRank * value("ossuaryRitesHitPointsPerRank", 120);
	}
}

int weeklyAllowanceRemaining(const CGTownInstance & town, ProjectType type)
{
	const int rank = activeExpansionRank(town, type);
	if(rank <= 0)
		return 0;
	const auto week = foundryWeek(town.cb->getCalendar());
	const auto & map = town.cb->gameState().getMap();
	return std::max(0, weeklyAllowanceCapacity(*town.cb, type, rank) - map.governorWeeklyAllowanceUsed(type, town.id, week));
}
}

namespace newHorizonsGovernors::detail
{
ExpansionQuoteRow expansionQuoteRow(const IGameInfoCallback & callback, ProjectType type)
{
	const auto * rules = rulesFor(type);
	if(!rules)
		throw std::runtime_error("Missing Governor expansion quote");
	const auto & fallback = rules->fallback;
	const auto at = [&](size_t index, int value) { return balanceAt(callback, rules->quoteKey, index, value); };
	return {at(0, fallback.gold), at(1, fallback.wood), at(2, fallback.ore), at(3, fallback.baseWork),
		at(4, fallback.workPerRank), std::clamp(at(5, fallback.maximumRank), 1, 5)};
}

std::optional<ProjectQuote> expansionRankQuote(const CGTownInstance & town, ProjectType type)
{
	const auto row = expansionQuoteRow(*town.cb, type);
	const int rank = currentLevel(town, type) + 1;
	if(rank < 1 || rank > row.maximumRank)
		return std::nullopt;
	ProjectQuote quote;
	quote.targetLevel = rank;
	quote.cost[GameResID::GOLD] = row.gold * rank;
	quote.cost[GameResID::WOOD] = row.wood * rank;
	quote.cost[GameResID::ORE] = row.ore * rank;
	quote.requiredWork = (row.baseWork + static_cast<int64_t>(row.workPerRank) * rank) * WORK_SCALE;
	return quote;
}
}
