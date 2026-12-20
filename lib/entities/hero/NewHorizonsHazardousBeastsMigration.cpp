/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsHazardousBeastsMigration.h"
#include "NewHorizonsPerkRules.h"
#include "../../json/JsonNode.h"

namespace newHorizonsBeastsMigration
{
namespace
{
const std::string FORTRESS_SKILL = "new-horizons:bulwarkOfTheMire";
const std::string SHROUD_SKILL = "new-horizons:shroudOfMalassa";
const std::string VANISH = "new-horizons:shroudOfMalassa.vanish";
const std::string PERMANENT_SHADOW = "new-horizons:shroudOfMalassa.permanentShadow";

bool removedPerk(const std::string & skill, const std::string & perk)
{
	return skill == FORTRESS_SKILL || (skill == SHROUD_SKILL && perk == VANISH);
}

bool namesRemovedPerk(const JsonNode & profile)
{
	if(!profile.isVector())
		return false;
	for(const auto & choice : profile.Vector())
		if(choice.isStruct() && choice["skill"].isString() && choice["perk"].isString()
			&& removedPerk(choice["skill"].String(), choice["perk"].String()))
			return true;
	return false;
}

void patchStartingPerks(JsonNode & captured, const JsonNode & shipped)
{
	if(!captured.isStruct() || !shipped.isStruct())
		return;
	auto & profiles = captured["startingPerkProfiles"];
	const auto & shippedProfiles = shipped["startingPerkProfiles"];
	if(!profiles.isStruct() || !shippedProfiles.isStruct())
		return;
	std::vector<std::string> heroes;
	for(const auto & [hero, profile] : profiles.Struct())
		if(namesRemovedPerk(profile))
			heroes.push_back(hero);
	for(const auto & hero : heroes)
	{
		if(shippedProfiles.Struct().contains(hero))
			profiles[hero] = shippedProfiles[hero];
		else
			profiles.Struct().erase(hero);
	}
}
}

bool needsMigration(const JsonNode & perks)
{
	return perks.isStruct() && !perks.Struct().contains("hazardousBeastsPolicy") && perks["skills"].isStruct()
		&& perks["skills"].Struct().contains(FORTRESS_SKILL);
}

JsonNode migratedPerkRules(const JsonNode & captured, const JsonNode & shipped)
{
	if(!needsMigration(captured) || !newHorizonsHeroes::usesHazardousBeastsPolicy(shipped)
		|| !shipped["skills"].Struct().contains(FORTRESS_SKILL) || !shipped["skills"].Struct().contains(SHROUD_SKILL))
		throw std::runtime_error("Hazardous Beasts migration requires an earlier capture and the shipped Skills");
	JsonNode result = captured;
	result["hazardousBeastsPolicy"] = shipped["hazardousBeastsPolicy"];
	result["skills"][FORTRESS_SKILL] = shipped["skills"][FORTRESS_SKILL];
	if(result["skills"].Struct().contains(SHROUD_SKILL))
		result["skills"][SHROUD_SKILL] = shipped["skills"][SHROUD_SKILL];
	return result;
}

JsonNode migratedDevelopment(const JsonNode & captured, const JsonNode & shipped)
{
	if(!captured.isStruct())
		throw std::runtime_error("Hazardous Beasts migration requires captured development rules");
	JsonNode result = captured;
	if(result["startingSkills"].isStruct())
		patchStartingPerks(result["startingSkills"], shipped["startingSkills"]);
	return result;
}

SelectionMigration migratedSelections(const std::vector<newHorizonsHeroes::PerkSelection> & selected)
{
	SelectionMigration result;
	for(const auto & selection : selected)
	{
		if(selection.skillId == FORTRESS_SKILL)
		{
			++result.refunded;
			continue;
		}
		if(selection.skillId == SHROUD_SKILL && selection.perkId == VANISH)
		{
			result.selections.push_back({SHROUD_SKILL, PERMANENT_SHADOW});
			++result.mapped;
			continue;
		}
		result.selections.push_back(selection);
	}
	return result;
}
}
