/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CMap.h"
#include "GovernorRules.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorProjectExpansion.h"

namespace
{
using newHorizonsGovernors::ProjectType;

bool expansionStatePresent(const newHorizonsGovernors::GovernorAdministrationState & state)
{
	using newHorizonsGovernors::requiresProjectExpansionFormat;
	return !state.weeklyAllowances.empty()
		|| std::ranges::any_of(state.projects, [](const auto & entry) { return requiresProjectExpansionFormat(entry.second.type); })
		|| std::ranges::any_of(state.trackRanks, [](const auto & entry) { return requiresProjectExpansionFormat(entry.first.type); });
}
}

int CMap::governorWeeklyAllowanceUsed(ProjectType type, ObjectInstanceID town, int week) const
{
	const auto found = governorAdministration.weeklyAllowances.find({type, town});
	return found != governorAdministration.weeklyAllowances.end() && found->second.week == week ? found->second.stores : 0;
}

void CMap::spendGovernorWeeklyAllowance(ProjectType type, ObjectInstanceID town, int week, int amount)
{
	const newHorizonsGovernors::ProjectTrackKey key{type, town};
	const auto found = governorAdministration.weeklyAllowances.find(key);
	const auto & rules = getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
	const int capacity = newHorizonsGovernors::weeklyAllowanceCapacity(rules, type, governorProjectRank(type, town));
	if(!town.hasValue() || week < 0 || amount < 1 || !newHorizonsGovernors::weeklyAllowanceType(type)
		|| (found != governorAdministration.weeklyAllowances.end() && found->second.week > week))
		throw std::runtime_error("Invalid Governor weekly allowance use");
	const int64_t total = static_cast<int64_t>(governorWeeklyAllowanceUsed(type, town, week)) + amount;
	if(total > capacity)
		throw std::runtime_error("Governor weekly allowance exceeds the completed rank");
	governorAdministration.weeklyAllowances.insert_or_assign(key, newHorizonsGovernors::WeeklyAllowanceUse{week, static_cast<int>(total)});
}

void CMap::validateGovernorExpansionSerialization(bool supported) const
{
	const auto & rules = getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
	governors::validateProjectExpansionSerialization(rules, supported);
	const bool enabled = supported && getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS)
		&& rules["projectExpansionVersion"].Integer() == 1 && rules["projectTrackVersion"].Integer() == 2
		&& rules["terrainProvisioningVersion"].Integer() == 1;
	if(!enabled && expansionStatePresent(governorAdministration))
		throw std::runtime_error("Governor project expansion state requires its captured rules and save format");
	for(const auto & [key, rank] : governorAdministration.trackRanks)
		if(newHorizonsGovernors::requiresProjectExpansionFormat(key.type)
			&& (rank > newHorizonsGovernors::expansionMaximumRank(rules, key.type) || !newHorizonsGovernors::expansionTrackType(key.type)))
			throw std::runtime_error("Governor expansion rank exceeds its captured maximum");
	// The full world rejects receipts dated after its current week once the map is bound.
	for(const auto & [key, receipt] : governorAdministration.weeklyAllowances)
		if(!dynamic_cast<const CGTownInstance *>(getObject(key.target)) || !newHorizonsGovernors::weeklyAllowanceType(key.type)
			|| receipt.week < 0 || receipt.stores < 1
			|| receipt.stores > newHorizonsGovernors::weeklyAllowanceCapacity(rules, key.type, governorProjectRank(key.type, key.target)))
			throw std::runtime_error("Invalid Governor weekly allowance receipt");
}

void CGameState::validateGovernorExpansionSerialization(bool supported) const
{
	if(map)
		map->validateGovernorExpansionSerialization(supported);
}
