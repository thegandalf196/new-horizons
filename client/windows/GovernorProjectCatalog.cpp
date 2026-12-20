/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectPicker.h"

#include <array>

namespace governorProjectUI
{
using newHorizonsGovernors::ProjectType;
namespace
{
using Category = ProjectCategory;
using Target = ProjectTarget;

constexpr std::array listings = {
	ProjectListing{ProjectType::PASTURES, Category::TERRAIN, Target::TOWN, "pastures"},
	ProjectListing{ProjectType::FISHERY, Category::TERRAIN, Target::TOWN, "fishery"},
	ProjectListing{ProjectType::CISTERNS, Category::TERRAIN, Target::TOWN, "cisterns"},
	ProjectListing{ProjectType::FORESTRY, Category::TERRAIN, Target::TOWN, "forestry"},
	ProjectListing{ProjectType::DESERT_WAYSTATIONS, Category::TERRAIN, Target::TOWN, "desert-waystations"},
	ProjectListing{ProjectType::STONE_QUARRY, Category::TERRAIN, Target::TOWN, "stone-quarry"},
	ProjectListing{ProjectType::SNOW_ROADS, Category::TERRAIN, Target::TOWN, "snow-roads"},
	ProjectListing{ProjectType::SALTING_PROGRAM, Category::TERRAIN, Target::TOWN, "salting-program"},
	ProjectListing{ProjectType::RECLAMATION_PROGRAM, Category::TERRAIN, Target::TOWN, "reclamation-program"},
	ProjectListing{ProjectType::SALT_THE_EARTH, Category::TERRAIN, Target::TOWN, "salt-the-earth"},
	ProjectListing{ProjectType::LAND_RECLAMATION, Category::TERRAIN, Target::TOWN, "land-reclamation"},
	ProjectListing{ProjectType::MINE, Category::ECONOMIC, Target::HOLDING, "mine"},
	ProjectListing{ProjectType::TAX_REFORM, Category::ECONOMIC, Target::TOWN, "tax-reform"},
	ProjectListing{ProjectType::PUBLIC_WORKS, Category::ECONOMIC, Target::TOWN, "public-works"},
	ProjectListing{ProjectType::COMMODITY_EXCHANGE, Category::ECONOMIC, Target::TOWN, "commodity-exchange"},
	ProjectListing{ProjectType::DWELLING, Category::MILITARY, Target::HOLDING, "dwelling"},
	ProjectListing{ProjectType::FORTIFICATIONS, Category::MILITARY, Target::TOWN, "fortifications"},
	ProjectListing{ProjectType::MINE_GUARDS, Category::MILITARY, Target::HOLDING, "mine-guards"},
	ProjectListing{ProjectType::GUARD_PROGRAM, Category::MILITARY, Target::HOLDING, "guard-program"},
	ProjectListing{ProjectType::ARMORY_DRILLS, Category::MILITARY, Target::TOWN, "armory-drills"},
	ProjectListing{ProjectType::RESEARCH_PROGRAM, Category::MAGIC, Target::TOWN, "research-program"},
	ProjectListing{ProjectType::SPELL_RESEARCH, Category::MAGIC, Target::SPELL, "spell-research"},
	ProjectListing{ProjectType::SCRIPTORIUM, Category::MAGIC, Target::SPELL, "scriptorium"},
	ProjectListing{ProjectType::JURISDICTION, Category::LOGISTICS, Target::TOWN, "jurisdiction"},
	ProjectListing{ProjectType::RELAY_STABLES, Category::FACTION, Target::TOWN, "relay-stables"},
	ProjectListing{ProjectType::LIBRARY_OBSERVATORY, Category::FACTION, Target::TOWN, "library-observatory"},
	ProjectListing{ProjectType::MYSTIC_POND, Category::FACTION, Target::TOWN, "mystic-pond"},
	ProjectListing{ProjectType::DEEP_PORTAL, Category::FACTION, Target::TOWN, "deep-portal"},
	ProjectListing{ProjectType::GATE_RELAY, Category::FACTION, Target::TOWN, "gate-relay"},
	ProjectListing{ProjectType::VISITING_FELLOWS, Category::FACTION, Target::TOWN, "visiting-fellows"},
	ProjectListing{ProjectType::ARCANE_RESERVOIR, Category::FACTION, Target::TOWN, "arcane-reservoir"},
	ProjectListing{ProjectType::STORMCLOUDS, Category::FACTION, Target::TOWN, "stormclouds"},
	ProjectListing{ProjectType::MESS_HALL, Category::FACTION, Target::TOWN, "mess-hall"},
	ProjectListing{ProjectType::CAPTAINS_QUARTERS, Category::FACTION, Target::TOWN, "captains-quarters"},
	ProjectListing{ProjectType::CHANGE_POND_FOCUS, Category::FACTION, Target::TOWN, "change-pond-focus"},
	ProjectListing{ProjectType::CHANGE_LIBRARY_FOCUS, Category::FACTION, Target::TOWN, "change-library-focus"},
	// No dedicated portraits yet: the picker falls back to the Faction category icon.
	ProjectListing{ProjectType::OSSUARY_RITES, Category::FACTION, Target::TOWN, "ossuary-rites"},
	ProjectListing{ProjectType::POST_HORSES, Category::FACTION, Target::TOWN, "post-horses"},
	ProjectListing{ProjectType::ROYAL_STABLES, Category::FACTION, Target::TOWN, "royal-stables"},
	ProjectListing{ProjectType::FOUNTAIN_PILGRIMAGE, Category::FACTION, Target::TOWN, "fountain-pilgrimage"},
	ProjectListing{ProjectType::FIRE_ADEPTS, Category::FACTION, Target::TOWN, "fire-adepts"},
	ProjectListing{ProjectType::INFERNAL_PACT, Category::FACTION, Target::TOWN, "infernal-pact"},
	ProjectListing{ProjectType::AMPLIFIER_ATTUNEMENT, Category::FACTION, Target::TOWN, "amplifier-attunement"},
	ProjectListing{ProjectType::PORTAL_ATTUNEMENT, Category::FACTION, Target::TOWN, "portal-attunement"},
	ProjectListing{ProjectType::WAR_SEMINARS, Category::FACTION, Target::TOWN, "war-seminars"},
	ProjectListing{ProjectType::BALLISTA_CREWS, Category::FACTION, Target::TOWN, "ballista-crews"},
	ProjectListing{ProjectType::BLOOD_RITES, Category::FACTION, Target::TOWN, "blood-rites"},
	ProjectListing{ProjectType::PHOENIX_ROOKERY, Category::FACTION, Target::TOWN, "phoenix-rookery"},
};

static_assert([] {
	std::array<bool, static_cast<size_t>(ProjectType::LAST) + 1> present{};
	present[static_cast<size_t>(ProjectType::NONE)] = true;
	present[static_cast<size_t>(ProjectType::FOUNDRY)] = true; // retired: saved ranks only, never offered
	for(const auto & listing : listings)
	{
		const auto index = static_cast<size_t>(listing.type);
		if(present[index])
			return false;
		present[index] = true;
	}
	for(const auto listed : present)
		if(!listed)
			return false;
	return true;
}());
}

std::span<const ProjectListing> projectListings()
{
	return listings;
}
}
