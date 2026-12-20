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
	int version = 1;
};

constexpr detail::ExpansionQuoteRow factionRow(int maximumRank)
{
	return {1500, 3, 3, 400, 200, maximumRank};
}

// Provisional values: see the private proposals governor-projects-expansion-provisional.md
// and governor-faction-programs-provisional.md.
constexpr ExpansionRules expansionRules[] = {
	{ProjectType::TAX_REFORM, "taxReformQuote", {1000, 3, 3, 400, 200, 5}},
	{ProjectType::PUBLIC_WORKS, "publicWorksQuote", {3000, 5, 5, 800, 0, 1}},
	{ProjectType::COMMODITY_EXCHANGE, "commodityExchangeQuote", {2500, 2, 2, 600, 0, 1}},
	{ProjectType::FORESTRY, "forestryQuote", {1000, 3, 3, 400, 200, 5}},
	{ProjectType::ARMORY_DRILLS, "armoryDrillsQuote", {1500, 3, 5, 400, 200, 3}},
	{ProjectType::OSSUARY_RITES, "ossuaryRitesQuote", {1500, 3, 3, 400, 200, 5}},
	{ProjectType::POST_HORSES, "postHorsesQuote", factionRow(5), 2},
	{ProjectType::ROYAL_STABLES, "royalStablesQuote", factionRow(2), 2},
	{ProjectType::FOUNTAIN_PILGRIMAGE, "fountainPilgrimageQuote", factionRow(3), 2},
	{ProjectType::FIRE_ADEPTS, "fireAdeptsQuote", factionRow(3), 2},
	{ProjectType::INFERNAL_PACT, "infernalPactQuote", factionRow(2), 2},
	{ProjectType::AMPLIFIER_ATTUNEMENT, "amplifierAttunementQuote", factionRow(5), 2},
	{ProjectType::PORTAL_ATTUNEMENT, "portalAttunementQuote", factionRow(5), 2},
	{ProjectType::WAR_SEMINARS, "warSeminarsQuote", factionRow(5), 2},
	{ProjectType::BALLISTA_CREWS, "ballistaCrewsQuote", factionRow(5), 2},
	{ProjectType::BLOOD_RITES, "bloodRitesQuote", factionRow(5), 2},
	{ProjectType::PHOENIX_ROOKERY, "phoenixRookeryQuote", factionRow(2), 2},
};

int capturedVersion(const JsonNode & rules)
{
	const auto & marker = rules["projectExpansionVersion"];
	return marker.getType() == JsonNode::JsonType::DATA_INTEGER ? static_cast<int>(marker.Integer()) : 0;
}

int capturedVersion(const IGameInfoCallback & callback)
{
	return projectTracksEnabled(callback) ? capturedVersion(callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)) : 0;
}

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
	return capturedVersion(callback) >= 1;
}

bool factionProgramsEnabled(const IGameInfoCallback & callback)
{
	return capturedVersion(callback) >= 2;
}

bool expansionTrackType(ProjectType type)
{
	return rulesFor(type) != nullptr;
}

int expansionMaximumRank(const IGameInfoCallback & callback, ProjectType type)
{
	return expansionTrackType(type) && capturedVersion(callback) >= rulesFor(type)->version
		? detail::expansionQuoteRow(callback, type).maximumRank : 0;
}

int expansionMaximumRank(const JsonNode & rules, ProjectType type)
{
	const auto * entry = rulesFor(type);
	if(!entry || capturedVersion(rules) < entry->version)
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
			return detail::factionProgramQuote(town, type);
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
	return type == ProjectType::PUBLIC_WORKS || type == ProjectType::ARMORY_DRILLS || type == ProjectType::OSSUARY_RITES
		|| type == ProjectType::WAR_SEMINARS;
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
		case ProjectType::WAR_SEMINARS:
			return 1;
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
