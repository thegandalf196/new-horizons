/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/mapObjects/GovernorProjects.h"
#include <cstddef>
#include <vector>

namespace NK2AI
{
class Nullkiller;

struct GovernorProjectDecision
{
	ObjectInstanceID town;
	newHorizonsGovernors::ProjectType type;
	ObjectInstanceID target;
	SpellID spell = SpellID::NONE;
	newHorizonsGovernors::ProjectQuote quote;
	int64_t score = 0;
	std::vector<int3> targetTiles;
};

struct GovernorAdministrationStats
{
	size_t towns = 0;
	size_t holdings = 0;
	size_t quoted = 0;
	size_t commissioned = 0;
};

/// Read-only deterministic decisions with a bounded number of quotes per town.
std::vector<GovernorProjectDecision> planGovernorProjects(const Nullkiller & ai,
	ResourceSet budget, GovernorAdministrationStats & stats);
GovernorAdministrationStats commissionAffordableGovernorProjects(Nullkiller & ai);
/// Incremental benefit over the bounded planning horizon, before project cost.
int64_t governorProjectValue(const Nullkiller & ai, const CGTownInstance & town,
	const GovernorProjectDecision & candidate, const std::vector<const CGHeroInstance *> & learners,
	size_t expansionHoldings);
}
