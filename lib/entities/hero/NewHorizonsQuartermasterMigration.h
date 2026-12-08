/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsPerkTypes.h"
#include <vector>

class JsonNode;

/// Load-time upgrade of Beta 12 equipment captures to the Quartermaster roster.
/// A capture qualifies when its perk registry has the Warcasting roster and the
/// equipment-era War Machines Triage, and no Quartermaster marker. Older
/// historical captures keep their recorded War Machines perks unchanged.
/// All functions are pure: the caller validates every result before mutating state.
namespace newHorizonsQuartermaster
{
DLL_LINKAGE bool needsRosterMigration(const JsonNode & capturedPerks);
/// The captured registry with the shipped War Machines and Quartermaster Skills and marker.
DLL_LINKAGE JsonNode migratedPerkRules(const JsonNode & capturedPerks, const JsonNode & shippedPerks);
/// World development: marker, both offer weights per class and the moved starting profiles.
DLL_LINKAGE JsonNode migratedWorldDevelopment(const JsonNode & captured, const JsonNode & shippedWorld);
/// One hero's resolved class development, patched the same way from the shipped world rules.
DLL_LINKAGE JsonNode migratedResolvedDevelopment(const JsonNode & captured, const JsonNode & shippedWorld,
	const std::string & heroClass);

struct DLL_LINKAGE SelectionMigration
{
	std::vector<newHorizonsHeroes::PerkSelection> selections;
	/// Quartermaster rank the hero needs for its kept perks; 0 when none moved.
	int quartermasterRank = 0;
	/// Moved perks dropped because their Quartermaster tier was already taken
	/// or the hero had no free Skill slot. Their War Machines tiers reopen.
	int refunded = 0;
};
/// Moves Surgeon (Basic), Battlefield Medic, Field Workshop, Quartermaster as
/// Ready Reserves (Advanced) and Triage (Expert) in acquisition order; the first
/// perk of each Quartermaster tier is kept. Without a free Skill slot none move.
/// A capture of the original Quartermaster table (its first perk still named Surgeon).
/// The revised table (2026-12-08) keeps every perk identifier at its tier, so only the
/// recorded names and descriptions need the shipped ones; selections stay valid.
DLL_LINKAGE bool needsPerkTableRefresh(const JsonNode & capturedPerks, const JsonNode & shippedPerks);
/// The captured registry with the shipped Quartermaster Skill entry.
DLL_LINKAGE JsonNode refreshedPerkTable(const JsonNode & capturedPerks, const JsonNode & shippedPerks);
DLL_LINKAGE SelectionMigration migratedSelections(const std::vector<newHorizonsHeroes::PerkSelection> & selected,
	bool freeSkillSlot);
}
