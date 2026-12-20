/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "GovernorRules.h"
#include "../json/JsonNode.h"
#include <algorithm>
#include <iterator>
#include <string_view>

namespace governors
{
namespace
{
struct RuleShape
{
	const char * key;
	size_t length;
	int64_t minimum;
	int64_t maximum;
};
const RuleShape governorRuleShapes[] = {
	{"projectTrackVersion", 0, 2, 2},
	{"terrainProvisioningVersion", 0, 1, 1},
	{"terrainProvisioningTilesPerStep", 0, 1, 1000},
	{"cisternBufferPerStep", 0, 1, 100},
	{"hallIncomePercent", 0, 0, 100},
	{"hallCostPercent", 0, 0, 100},
	{"interregnumDays", 0, 0, 365},
	{"maximumExpansions", 0, 0, 5},
	{"baseWork", 0, 1, 1000000},
	{"rankBonusPercent", 0, 0, 1000},
	{"rateCapPercent", 0, 100, 1000},
	{"attributeCapPercent", 0, 0, 1000},
	{"scholarBonusPercent", 0, 0, 1000},
	{"externalRecruiterBonusPercent", 0, 0, 1000},
	{"dwellingCoreGrowthPerGrade", 0, 0, 1000000},
	{"dwellingEliteGrowthPerGrade", 0, 0, 1000000},
	{"fortHpPerGrade", 0, 0, 1000000},
	{"researchBaseWork", 0, 1, 1000000},
	{"researchLevelWork", 0, 1, 1000000},
	{"researchGoldPerLevel", 0, 0, 1000000},
	{"researchRarePerLevel", 0, 0, 1000000},
	{"initialRadii", 4, 1, 32},
	{"hallExperience", 4, 0, 1000000},
	{"townExperienceBase", 0, 0, 1000000},
	{"townExperiencePerLevel", 0, 0, 1000000},
	{"jurisdictionWork", 3, 1, 1000000},
	{"jurisdictionGold", 3, 0, 1000000},
	{"mineWork", 2, 1, 1000000},
	{"mineGold", 2, 0, 1000000},
	{"mineWood", 2, 0, 1000000},
	{"mineOre", 2, 0, 1000000},
	{"mineCostMultiplierPercent", 7, 0, 1000},
	{"mineOutputPerGrade", 7, 0, 1000000},
	{"dwellingCoreWork", 2, 1, 1000000},
	{"dwellingEliteWork", 2, 1, 1000000},
	{"dwellingBaseGold", 2, 0, 1000000},
	{"dwellingCreatureGoldMultiplier", 2, 0, 1000000},
	{"dwellingWood", 2, 0, 1000000},
	{"dwellingOre", 2, 0, 1000000},
	{"fortWork", 2, 1, 1000000},
	{"fortGold", 2, 0, 1000000},
	{"fortWood", 2, 0, 1000000},
	{"fortOre", 2, 0, 1000000},
	{"guardProgramWork", 5, 1, 1000000},
	{"guardProgramGold", 5, 0, 1000000},
	{"guardProgramCapacity", 5, 1, 100},
	{"researchProgramWork", 5, 1, 1000000},
	{"researchProgramGold", 5, 0, 1000000},
	{"researchProgramBonusPercent", 5, 0, 100},
	// Project expansion. Quote rows: gold, wood, ore per rank, base work, work per rank, maximum rank.
	{"projectExpansionVersion", 0, 1, 2},
	{"taxReformGoldPerRank", 0, 0, 100000},
	{"publicWorksOrdersPerWeek", 0, 1, 7},
	{"commodityExchangeMarkets", 0, 1, 8},
	{"forestryTilesPerStep", 0, 1, 1000},
	{"forestryWoodPerStep", 0, 0, 100},
	{"fisheryTilesPerStep", 0, 1, 1000},
	{"fisheryGrowthPerStep", 0, 0, 100},
	{"armoryDrillsSkillPerRank", 0, 0, 100},
	{"armoryDrillsPerWeek", 0, 1, 7},
	{"scriptoriumGoldPerLevel", 0, 0, 1000000},
	{"scriptoriumBaseWork", 0, 1, 1000000},
	{"scriptoriumLevelWork", 0, 0, 1000000},
	{"ossuaryRitesHitPointsPerRank", 0, 0, 100000},
	{"taxReformQuote", 6, 0, 1000000},
	{"publicWorksQuote", 6, 0, 1000000},
	{"commodityExchangeQuote", 6, 0, 1000000},
	{"forestryQuote", 6, 0, 1000000},
	{"armoryDrillsQuote", 6, 0, 1000000},
	{"ossuaryRitesQuote", 6, 0, 1000000},
	{"fisheryQuote", 6, 0, 1000000},
	// Faction programs (projectExpansionVersion 2).
	{"postHorsesQuote", 6, 0, 1000000},
	{"royalStablesQuote", 6, 0, 1000000},
	{"fountainPilgrimageQuote", 6, 0, 1000000},
	{"fireAdeptsQuote", 6, 0, 1000000},
	{"infernalPactQuote", 6, 0, 1000000},
	{"amplifierAttunementQuote", 6, 0, 1000000},
	{"portalAttunementQuote", 6, 0, 1000000},
	{"warSeminarsQuote", 6, 0, 1000000},
	{"ballistaCrewsQuote", 6, 0, 1000000},
	{"bloodRitesQuote", 6, 0, 1000000},
	{"phoenixRookeryQuote", 6, 0, 1000000},
};

bool ruleFrom(std::string_view first, std::string_view key)
{
	const auto start = std::find_if(std::begin(governorRuleShapes), std::end(governorRuleShapes),
		[first](const RuleShape & shape) { return std::string_view(shape.key) == first; });
	return std::any_of(start, std::end(governorRuleShapes), [key](const RuleShape & shape) { return key == shape.key; });
}

// Every rule from the expansion marker onwards belongs to the expansion policy; faction programs come last.
bool expansionRule(std::string_view key)
{
	return ruleFrom("projectExpansionVersion", key);
}

bool factionProgramRule(std::string_view key)
{
	return ruleFrom("postHorsesQuote", key);
}

void validateExpansionQuote(const JsonNode & row, const std::string & key)
{
	// Base work and the maximum rank must allow a commission; ranks stay within the five-rank track.
	const auto & values = row.Vector();
	if(values.at(3).Integer() < 1 || values.at(5).Integer() < 1 || values.at(5).Integer() > 5)
		throw std::runtime_error("Invalid Governor expansion quote: " + key);
}

void validateGovernorInteger(const JsonNode & value, const RuleShape & shape)
{
	if(value.getType() != JsonNode::JsonType::DATA_INTEGER
		|| value.Integer() < shape.minimum || value.Integer() > shape.maximum)
		throw std::runtime_error(std::string("Invalid Governor rule integer: ") + shape.key);
}
}

bool projectExpansionRule(std::string_view key)
{
	return expansionRule(key);
}

void validateTerrainProvisioningSerialization(const JsonNode & rules, bool supported)
{
	if(!supported && (!rules["terrainProvisioningVersion"].isNull()
		|| !rules["terrainProvisioningTilesPerStep"].isNull() || !rules["cisternBufferPerStep"].isNull()))
		throw std::runtime_error("Terrain provisioning requires the Governor terrain prototype format");
}

void validateProjectExpansionSerialization(const JsonNode & rules, int formatLevel)
{
	if(!rules.isStruct())
		return;
	const auto & version = rules["projectExpansionVersion"];
	const bool marker = !version.isNull();
	const bool factionPrograms = version.getType() == JsonNode::JsonType::DATA_INTEGER && version.Integer() >= 2;
	for(const auto & [key, value] : rules.Struct())
	{
		if(!expansionRule(key))
			continue;
		if(formatLevel < 1)
			throw std::runtime_error("Governor project expansion rules require the project expansion save format");
		if(!marker)
			throw std::runtime_error("Governor project expansion rules require the captured expansion policy");
		if(factionProgramRule(key) && !factionPrograms)
			throw std::runtime_error("Governor faction program rules require the captured faction program policy");
	}
	if(factionPrograms && formatLevel < 2)
		throw std::runtime_error("Governor faction programs require the faction program save format");
}

void validateRules(const JsonNode & rules, bool supported, bool tracksSupported, bool developmentExperienceSupported,
	bool terrainProvisioningSupported, int expansionLevel)
{
	if(!rules.isStruct())
		throw std::runtime_error("Governor rules must be an object");
	if(!supported && !rules.Struct().empty())
		throw std::runtime_error("Captured Governor rules require save format 1183");
	const bool developmentExperience = !rules["townExperienceBase"].isNull();
	if(developmentExperience != !rules["townExperiencePerLevel"].isNull())
		throw std::runtime_error("Town development experience requires both the base and per-level values");
	if(developmentExperience && !developmentExperienceSupported)
		throw std::runtime_error("Town development experience requires the town specialization format");

	const bool tracks = !rules["projectTrackVersion"].isNull();
	validateTerrainProvisioningSerialization(rules, terrainProvisioningSupported);
	const bool provisioning = !rules["terrainProvisioningVersion"].isNull();
	if((provisioning && !tracks) || (!provisioning && (!rules["terrainProvisioningTilesPerStep"].isNull()
		|| !rules["cisternBufferPerStep"].isNull())))
		throw std::runtime_error("Terrain provisioning requires captured Governor project tracks and policy");
	bool newKeys = tracks || !rules["hallIncomePercent"].isNull() || !rules["hallCostPercent"].isNull();
	for(const auto key : {"guardProgramWork", "guardProgramGold", "guardProgramCapacity", "researchProgramWork", "researchProgramGold", "researchProgramBonusPercent"})
	{
		if(rules[key].isNull())
			continue;
		newKeys = true;
		if(!tracks)
			throw std::runtime_error("Governor program rules require the captured track policy");
	}
	if(!tracksSupported && newKeys)
		throw std::runtime_error("Five-rank Governor rules require save format 1184");
	validateProjectExpansionSerialization(rules, expansionLevel);
	if(!rules["projectExpansionVersion"].isNull() && (!tracks || !provisioning))
		throw std::runtime_error("Governor project expansion requires the captured track and terrain policies");
	if(!tracks && rules["maximumExpansions"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& rules["maximumExpansions"].Integer() > 3)
		throw std::runtime_error("Legacy Governor expansion cap exceeds three");
	for(const auto & [key, value] : rules.Struct())
	{
		if(key == "aiAdministration")
		{
			if(!value.isBool())
				throw std::runtime_error("Governor AI administration must be a boolean");
			continue;
		}
		const auto shape = std::find_if(std::begin(governorRuleShapes), std::end(governorRuleShapes),
			[&key](const RuleShape & candidate) { return key == candidate.key; });
		if(shape == std::end(governorRuleShapes))
			throw std::runtime_error("Unknown Governor rule: " + key);
		if(shape->length == 0)
			validateGovernorInteger(value, *shape);
		else
		{
			const size_t expected = tracks && (shape->length == 2 || key == "jurisdictionWork" || key == "jurisdictionGold")
				? (shape->length == 2 ? 4 : 5) : shape->length;
			if(!value.isVector() || value.Vector().size() != expected)
				throw std::runtime_error("Invalid Governor rule array: " + key);
			for(const auto & item : value.Vector())
				validateGovernorInteger(item, *shape);
			if(shape->length == 6)
				validateExpansionQuote(value, key);
		}
	}
}
}
