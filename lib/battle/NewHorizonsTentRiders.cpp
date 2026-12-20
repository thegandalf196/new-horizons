/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsTentRiders.h"
#include "CUnitState.h"
#include "tentActions/TentActionRules.h"
#include <algorithm>
#include <stdexcept>

namespace newHorizonsEquipment
{
const battle::TentRiderState & tentRiders(const battle::Unit & unit)
{
	static const battle::TentRiderState absent;
	const auto * state = dynamic_cast<const battle::CUnitState *>(&unit);
	return state ? state->tentRiders : absent;
}

battle::TentRiderState tentTonicGrant(int supply, int outputPercent, int restorationPercent)
{
	if(outputPercent < 0 || outputPercent > 100 || restorationPercent < 0)
		throw std::invalid_argument("Invalid Tent tonic scaling");
	battle::TentRiderState result;
	const auto percent = int64_t{outputPercent} * restorationPercent / 100;
	result.tonicBasisPoints = static_cast<int32_t>(std::min<int64_t>(100000,
		tentActions::scalePercent(tentActions::yurtTonicBasisPoints(supply), percent)));
	result.tonicCapHP = tentActions::scalePercent(tentActions::yurtTonicCap(supply), percent);
	if(result.tonicBasisPoints == 0 || result.tonicCapHP == 0)
		result.clear();
	return result;
}

bool grantTentTonic(battle::TentRiderState & current, const battle::TentRiderState & grant)
{
	if(grant.tonicBasisPoints == 0)
		return false;
	const auto before = current;
	current.tonicBasisPoints = std::max(current.tonicBasisPoints, grant.tonicBasisPoints);
	current.tonicCapHP = std::max(current.tonicCapHP, grant.tonicCapHP);
	return current != before;
}

int64_t tentTonicRestoration(const battle::TentRiderState & tonic, int64_t removedHP)
{
	if(!tonic.tonicArmed || removedHP <= 0)
		return 0;
	return std::min(tonic.tonicCapHP, tentActions::scaleBasisPoints(removedHP, tonic.tonicBasisPoints));
}
}
