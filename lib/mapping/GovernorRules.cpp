/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "GovernorRules.h"
#include "../json/JsonNode.h"
#include <algorithm>
#include <iterator>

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
};

void validateGovernorInteger(const JsonNode & value, const RuleShape & shape)
{
	if(value.getType() != JsonNode::JsonType::DATA_INTEGER
		|| value.Integer() < shape.minimum || value.Integer() > shape.maximum)
		throw std::runtime_error(std::string("Invalid Governor rule integer: ") + shape.key);
}
}

void validateTerrainProvisioningSerialization(const JsonNode & rules, bool supported)
{
	if(!supported && (!rules["terrainProvisioningVersion"].isNull()
		|| !rules["terrainProvisioningTilesPerStep"].isNull() || !rules["cisternBufferPerStep"].isNull()))
		throw std::runtime_error("Terrain provisioning requires the Governor terrain prototype format");
}

void validateRules(const JsonNode & rules, bool supported, bool tracksSupported, bool developmentExperienceSupported,
	bool terrainProvisioningSupported)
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
		}
	}
}
}
