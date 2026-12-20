/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../ResourceSet.h"
#include "../constants/EntityIdentifiers.h"

#include <vector>

class CGTownInstance;

namespace newHorizonsGovernors
{
enum class TownIncomeSource
{
	BUILDING,
	STEWARDSHIP, // Stewardship perk's Hall bonus (Estates policy 3)
	GOVERNOR,
	STEWARD,
	PASTURES,
	FISHERY,
	TAX_REFORM,
	TOWN_BONUS,
	BRIMSTONE,
	SPECIALIZATION,
	HANDICAP
};

struct TownIncomeRow
{
	TownIncomeSource source;
	ResourceSet amount;
	BuildingID building = BuildingID::NONE;
};

struct TownIncomeBreakdown
{
	std::vector<TownIncomeRow> rows;
	ResourceSet total;
};

/// Nonzero signed sources, including the exact final handicap difference.
DLL_LINKAGE TownIncomeBreakdown townIncomeBreakdown(const CGTownInstance & town);
}
