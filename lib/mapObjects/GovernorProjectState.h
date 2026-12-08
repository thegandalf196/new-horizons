/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../ResourceSet.h"
#include "../constants/EntityIdentifiers.h"
#include "../int3.h"
#include "GovernorProjectFocus.h"

#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace newHorizonsGovernors
{
enum class ProjectType : int8_t
{
	NONE,
	JURISDICTION,
	MINE,
	DWELLING,
	FORTIFICATIONS,
	SPELL_RESEARCH,
	MINE_GUARDS,
	RESEARCH_PROGRAM,
	GUARD_PROGRAM,
	PASTURES,
	FISHERY,
	CISTERNS,
	DESERT_WAYSTATIONS,
	STONE_QUARRY,
	SNOW_ROADS,
	SALT_THE_EARTH,
	LAND_RECLAMATION,
	RELAY_STABLES,
	LIBRARY_OBSERVATORY,
	MYSTIC_POND,
	DEEP_PORTAL,
	GATE_RELAY,
	VISITING_FELLOWS,
	ARCANE_RESERVOIR,
	STORMCLOUDS,
	MESS_HALL,
	CAPTAINS_QUARTERS,
	SALTING_PROGRAM,
	RECLAMATION_PROGRAM,
	CHANGE_POND_FOCUS,
	CHANGE_LIBRARY_FOCUS,
	FOUNDRY,
	// Project expansion: captured by projectExpansionVersion and its save format.
	TAX_REFORM,
	PUBLIC_WORKS,
	COMMODITY_EXCHANGE,
	FORESTRY,
	ARMORY_DRILLS,
	SCRIPTORIUM,
	OSSUARY_RITES,
	// Faction programs: captured by projectExpansionVersion 2 and their save format.
	POST_HORSES,
	ROYAL_STABLES,
	FOUNTAIN_PILGRIMAGE,
	FIRE_ADEPTS,
	INFERNAL_PACT,
	AMPLIFIER_ATTUNEMENT,
	PORTAL_ATTUNEMENT,
	WAR_SEMINARS,
	BALLISTA_CREWS,
	BLOOD_RITES,
	PHOENIX_ROOKERY,
	LAST = PHOENIX_ROOKERY
};

/// Types after Foundry need the project expansion save format.
inline bool requiresProjectExpansionFormat(ProjectType type)
{
	return type > ProjectType::FOUNDRY;
}

/// Types after Ossuary Rites need the faction program save format.
inline bool requiresFactionProgramFormat(ProjectType type)
{
	return type > ProjectType::OSSUARY_RITES;
}

/// Orders that name a spell rather than a rank.
inline bool spellProjectType(ProjectType type)
{
	return type == ProjectType::SPELL_RESEARCH || type == ProjectType::SCRIPTORIUM;
}

template<typename Handler> void rejectUnsupportedProjectType(const Handler & h, ProjectType type)
{
	if(requiresProjectExpansionFormat(type) && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION))
		throw std::runtime_error("This Governor project requires the project expansion save format");
	if(requiresFactionProgramFormat(type) && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS))
		throw std::runtime_error("This Governor project requires the faction program save format");
}

struct ProjectTrackKey
{
	ProjectType type = ProjectType::NONE;
	ObjectInstanceID target = ObjectInstanceID::NONE;
	bool operator==(const ProjectTrackKey &) const = default;
	bool operator<(const ProjectTrackKey & other) const
	{
		return type != other.type ? type < other.type : target < other.target;
	}
	template<typename Handler> void serialize(Handler & h)
	{
		const bool supportsFoundry = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES);
		if(h.saving && !supportsFoundry && type == ProjectType::FOUNDRY)
			throw std::runtime_error("Foundry rank requires the terrain project prototype save format");
		if(h.saving)
			rejectUnsupportedProjectType(h, type);
		h & type;
		if(!supportsFoundry && type == ProjectType::FOUNDRY)
			throw std::runtime_error("Foundry rank requires the terrain project prototype save format");
		rejectUnsupportedProjectType(h, type);
		h & target;
	}
};

inline constexpr int64_t WORK_SCALE = 100;
// The rule schema bounds base and per-level work to one million each.
inline constexpr int64_t MAX_PROJECT_WORK = WORK_SCALE * 5'000'000;

struct DLL_LINKAGE ProjectState
{
	ProjectType type = ProjectType::NONE;
	ObjectInstanceID target = ObjectInstanceID::NONE;
	SpellID spell = SpellID::NONE;
	PlayerColor owner = PlayerColor::NEUTRAL;
	int32_t targetLevel = 0;
	int64_t requiredWork = 0;
	int64_t completedWork = 0;
	ResourceSet paidCost;
	std::vector<int3> targetTiles;
	ProjectFocus focus = ProjectFocus::NONE;

	bool operator==(const ProjectState &) const = default;
	bool empty() const { return type == ProjectType::NONE; }
	void validate() const;
	bool requiresProjectTracksFormat() const;

	template<typename Handler> void serialize(Handler & h)
	{
		const bool tracksSupported = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS);
		const bool supportsFoundry = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES);
		if(h.saving && !supportsFoundry && type == ProjectType::FOUNDRY)
			throw std::runtime_error("Foundry requires the terrain project prototype save format");
		if(h.saving && !tracksSupported && requiresProjectTracksFormat())
			throw std::runtime_error("Governor project requires the five-rank project format");
		if(h.saving)
			rejectUnsupportedProjectType(h, type);
		const auto fields = [&h](ProjectState & state)
		{
			h & state.type;
			h & state.target;
			h & state.spell;
			h & state.owner;
			h & state.targetLevel;
			h & state.requiredWork;
			h & state.completedWork;
			h & state.paidCost;
			if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS))
			{
				h & state.targetTiles;
				h & state.focus;
			}
		};
		if(h.saving)
		{
			validate();
			fields(*this);
		}
		else
		{
			ProjectState candidate;
			fields(candidate);
			if(!supportsFoundry && candidate.type == ProjectType::FOUNDRY)
				throw std::runtime_error("Foundry requires the terrain project prototype save format");
			rejectUnsupportedProjectType(h, candidate.type);
			candidate.validate();
			*this = std::move(candidate);
		}
	}
};
}
