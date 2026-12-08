/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsQuartermasterMigration.h"
#include "NewHorizonsPerkRules.h"
#include "../../json/JsonNode.h"
#include <array>
#include <set>
#include <string_view>

namespace newHorizonsQuartermaster
{
namespace
{
constexpr std::string_view MIGRATION_WAR_MACHINES_ID = "new-horizons:warMachines";
constexpr std::string_view MIGRATION_QUARTERMASTER_ID = "new-horizons:quartermaster";
struct QuartermasterMovedPerk
{
	std::string_view legacy;
	std::string_view current;
	int tier;
};
constexpr std::array<QuartermasterMovedPerk, 5> QUARTERMASTER_MOVED_PERKS{{
	{"new-horizons:warMachines.surgeon", "new-horizons:quartermaster.surgeon", 1},
	{"new-horizons:warMachines.quartermaster", "new-horizons:quartermaster.readyReserves", 2},
	{"new-horizons:warMachines.battlefieldMedic", "new-horizons:quartermaster.battlefieldMedic", 2},
	{"new-horizons:warMachines.fieldWorkshop", "new-horizons:quartermaster.fieldWorkshop", 2},
	{"new-horizons:warMachines.triage", "new-horizons:quartermaster.triage", 3},
}};

const QuartermasterMovedPerk * movedQuartermasterPerk(const std::string & skill, const std::string & perk)
{
	if(skill != MIGRATION_WAR_MACHINES_ID)
		return nullptr;
	for(const auto & entry : QUARTERMASTER_MOVED_PERKS)
		if(perk == entry.legacy)
			return &entry;
	return nullptr;
}

bool referencesMovedQuartermasterPerk(const JsonNode & profile)
{
	if(!profile.isVector())
		return false;
	for(const auto & choice : profile.Vector())
		if(choice.isStruct() && choice["skill"].isString() && choice["perk"].isString()
			&& movedQuartermasterPerk(choice["skill"].String(), choice["perk"].String()))
			return true;
	return false;
}

void patchQuartermasterStartingSkills(JsonNode & captured, const JsonNode & shipped)
{
	if(!captured.isStruct() || !shipped.isStruct())
		return;
	auto & perkProfiles = captured["startingPerkProfiles"];
	const auto & shippedPerks = shipped["startingPerkProfiles"];
	const auto & shippedSkills = shipped["startingDevelopmentProfiles"];
	if(!perkProfiles.isStruct() || !shippedPerks.isStruct())
		return;
	std::vector<std::string> heroes;
	for(const auto & [hero, profile] : perkProfiles.Struct())
		if(referencesMovedQuartermasterPerk(profile) && shippedPerks.Struct().contains(hero))
			heroes.push_back(hero);
	for(const auto & hero : heroes)
	{
		perkProfiles[hero] = shippedPerks[hero];
		auto & skills = captured["startingDevelopmentProfiles"];
		if(skills.isStruct() && skills.Struct().contains(hero) && shippedSkills.isStruct()
			&& shippedSkills.Struct().contains(hero))
			skills[hero] = shippedSkills[hero];
	}
}

void patchQuartermasterWeightRow(JsonNode & row, const JsonNode & shippedRow)
{
	if(!row.isStruct() || !shippedRow.isStruct())
		return;
	for(const auto key : {MIGRATION_WAR_MACHINES_ID, MIGRATION_QUARTERMASTER_ID})
	{
		const std::string id(key);
		if(shippedRow.Struct().contains(id))
			row[id] = shippedRow[id];
	}
}
}

bool needsRosterMigration(const JsonNode & perks)
{
	if(!perks.isStruct() || !perks.Struct().contains("warcastPolicy") || perks.Struct().contains("quartermasterPolicy"))
		return false;
	const auto & warMachines = perks["skills"][std::string(MIGRATION_WAR_MACHINES_ID)];
	if(!warMachines.isStruct() || !warMachines["perks"].isVector())
		return false;
	for(const auto & perk : warMachines["perks"].Vector())
		if(perk["id"].isString() && perk["id"].String() == "new-horizons:warMachines.triage")
			return true;
	return false;
}

JsonNode migratedPerkRules(const JsonNode & captured, const JsonNode & shipped)
{
	const std::string warMachines(MIGRATION_WAR_MACHINES_ID);
	const std::string quartermaster(MIGRATION_QUARTERMASTER_ID);
	if(!needsRosterMigration(captured) || !newHorizonsHeroes::usesQuartermasterPolicy(shipped)
		|| !shipped["skills"].Struct().contains(warMachines) || !shipped["skills"].Struct().contains(quartermaster))
		throw std::runtime_error("Quartermaster migration requires a Beta 12 capture and the shipped roster");
	JsonNode result = captured;
	result["quartermasterPolicy"] = shipped["quartermasterPolicy"];
	result["skills"][warMachines] = shipped["skills"][warMachines];
	result["skills"][quartermaster] = shipped["skills"][quartermaster];
	return result;
}

bool needsPerkTableRefresh(const JsonNode & captured, const JsonNode & shipped)
{
	const std::string quartermaster(MIGRATION_QUARTERMASTER_ID);
	if(!captured.isStruct() || !captured.Struct().contains("quartermasterPolicy") || !shipped.isStruct()
		|| !captured["skills"].isStruct() || !captured["skills"].Struct().contains(quartermaster)
		|| !shipped["skills"].isStruct() || !shipped["skills"].Struct().contains(quartermaster))
		return false;
	const auto & old = captured["skills"][quartermaster]["perks"];
	const auto & current = shipped["skills"][quartermaster]["perks"];
	if(!old.isVector() || !current.isVector() || old.Vector().size() != current.Vector().size()
		|| old.Vector().empty() || old.Vector().front()["name"].String() != "Surgeon")
		return false;
	for(size_t index = 0; index < old.Vector().size(); ++index)
		if(old.Vector()[index]["id"] != current.Vector()[index]["id"]
			|| old.Vector()[index]["requires"] != current.Vector()[index]["requires"])
			return false;
	return true;
}

JsonNode refreshedPerkTable(const JsonNode & captured, const JsonNode & shipped)
{
	if(!needsPerkTableRefresh(captured, shipped))
		throw std::runtime_error("Quartermaster perk table refresh requires an original-table capture");
	const std::string quartermaster(MIGRATION_QUARTERMASTER_ID);
	JsonNode result = captured;
	result["skills"][quartermaster] = shipped["skills"][quartermaster];
	return result;
}

JsonNode migratedWorldDevelopment(const JsonNode & captured, const JsonNode & shipped)
{
	if(!newHorizonsHeroes::usesQuartermasterPolicy(shipped) || !captured.isStruct())
		throw std::runtime_error("Quartermaster migration requires the shipped hero rules");
	JsonNode result = captured;
	result["quartermasterPolicy"] = shipped["quartermasterPolicy"];
	if(result["skillOfferWeights"].isStruct())
		for(auto & [heroClass, row] : result["skillOfferWeights"].Struct())
			patchQuartermasterWeightRow(row, shipped["skillOfferWeights"][heroClass]);
	patchQuartermasterStartingSkills(result["startingSkills"], shipped["startingSkills"]);
	return result;
}

JsonNode migratedResolvedDevelopment(const JsonNode & captured, const JsonNode & shipped, const std::string & heroClass)
{
	if(!newHorizonsHeroes::usesQuartermasterPolicy(shipped) || !captured.isStruct())
		throw std::runtime_error("Quartermaster migration requires the shipped hero rules");
	JsonNode result = captured;
	result["quartermasterPolicy"] = shipped["quartermasterPolicy"];
	patchQuartermasterWeightRow(result["skillOfferWeights"], shipped["skillOfferWeights"][heroClass]);
	patchQuartermasterStartingSkills(result["startingSkills"], shipped["startingSkills"]);
	return result;
}

SelectionMigration migratedSelections(const std::vector<newHorizonsHeroes::PerkSelection> & selected, bool freeSkillSlot)
{
	SelectionMigration result;
	std::vector<newHorizonsHeroes::PerkSelection> movedSelections;
	std::set<int> tiers;
	for(const auto & selection : selected)
	{
		const auto * entry = movedQuartermasterPerk(selection.skillId, selection.perkId);
		if(!entry)
		{
			result.selections.push_back(selection);
			continue;
		}
		if(!freeSkillSlot || !tiers.insert(entry->tier).second)
		{
			++result.refunded;
			continue;
		}
		movedSelections.push_back({std::string(MIGRATION_QUARTERMASTER_ID), std::string(entry->current)});
		result.quartermasterRank = std::max(result.quartermasterRank, entry->tier);
	}
	result.selections.insert(result.selections.end(), movedSelections.begin(), movedSelections.end());
	return result;
}
}
