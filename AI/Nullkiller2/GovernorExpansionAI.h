/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"

namespace NK2AI
{
/// Quotes the provisional expansion projects of one town through the planner's consider callback.
/// Scriptorium copies share the research quote limit; their quote rejects spells no other guild holds.
template<typename Consider>
void considerExpansionProjects(const IGameInfoCallback & callback, const CGTownInstance & town, size_t spellQuotes,
	Consider && consider)
{
	using newHorizonsGovernors::ProjectType;
	if(!newHorizonsGovernors::projectExpansionEnabled(callback))
		return;
	for(const auto type : {ProjectType::TAX_REFORM, ProjectType::PUBLIC_WORKS, ProjectType::COMMODITY_EXCHANGE,
		ProjectType::FORESTRY, ProjectType::ARMORY_DRILLS, ProjectType::OSSUARY_RITES})
		consider(type, town.id);
	const auto copies = newHorizonsGovernors::scriptoriumCandidates(town);
	for(size_t index = 0; index < std::min(spellQuotes, copies.size()); ++index)
		consider(ProjectType::SCRIPTORIUM, town.id, copies[index]);
}
}
