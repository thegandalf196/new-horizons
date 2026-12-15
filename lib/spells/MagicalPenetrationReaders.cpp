/*
 * MagicalPenetrationReaders.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "MagicalPenetrationReaders.h"
#include "MagicalDamageReduction.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusList.h"
#include "../json/JsonNode.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace spells
{
std::vector<int> capturedMdrPenetrations(const JsonNode & captured, uint32_t targetUnitId,
	const IBattleInfo * battle)
{
	if(!captured.isStruct())
		return {};
	std::vector<int> result;
	// Lua serializes numbers as floats. Admit only exact integral values in the
	// same bounded domain as native integer payloads, without truncating input.
	const auto validInteger = [](const JsonNode & value, double maximum)
	{
		return value.isNumber() && std::isfinite(value.Float())
			&& value.Float() >= 0 && value.Float() <= maximum
			&& std::floor(value.Float()) == value.Float();
	};
	const auto & contributors = captured["penetrations"];
	if(!contributors.isNull())
	{
		if(!contributors.isVector() || contributors.Vector().size() > 32)
			return {};
		for(const auto & contributor : contributors.Vector())
		{
			if(!validInteger(contributor, 100))
				return {};
			result.push_back(static_cast<int>(contributor.Integer()));
		}
	}
	const auto & focusedPercent = captured["focusedPenetrationPercent"];
	const auto & focusedTarget = captured["focusedTargetUnitId"];
	if(!focusedPercent.isNull() || !focusedTarget.isNull())
	{
		if(!validInteger(focusedPercent, 100)
			|| !validInteger(focusedTarget, std::numeric_limits<uint32_t>::max()))
			return {};
		if(static_cast<uint32_t>(focusedTarget.Integer()) == targetUnitId)
			result.push_back(static_cast<int>(focusedPercent.Integer()));
	}
	if(battle)
	{
		const auto formula = capturedOverwhelmingFormula(captured);
		if(formula && battle->getOverwhelmingFormulaState(formula->side).canPenetrate(formula->token))
			result.push_back(50);
	}
	return result;
}

std::vector<int> targetMdrPenetrations(const battle::Unit & target)
{
	std::vector<int> result;
	const auto penetrationBonuses = target.getBonusesOfType(BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION);
	for(const auto & bonus : *penetrationBonuses)
		if(bonus->val > 0)
			result.push_back(std::clamp(bonus->val, 0, 100));
	return result;
}
}
