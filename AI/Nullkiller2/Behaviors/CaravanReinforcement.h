/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../Goals/DispatchCaravan.h"

namespace NK2AI
{

/// Evaluate one dispatch for a main hero's recruitment hub or a specific town threat.
DLL_EXPORT std::optional<Goals::DispatchCaravan> planCaravanReinforcement(const Nullkiller & ai,
	const CGTownInstance & destination, const HitMapInfo * defenceThreat = nullptr,
	ObjectInstanceID requiredOrigin = ObjectInstanceID::NONE);

DLL_EXPORT std::optional<Goals::DispatchCaravan> planCaravanRedirection(const Nullkiller & ai, const caravans::Caravan & caravan);

/// Add the earliest uncovered reinforcement need to the existing defense planner.
void addCaravanDefenceGoal(Goals::TGoalVec & tasks, const Nullkiller & ai, const CGTownInstance & town,
	const std::vector<HitMapInfo> & threats, const HitMapInfo & maximumDanger, const std::vector<AIPath> & paths);

}
