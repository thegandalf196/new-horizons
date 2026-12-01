/*
 * CreatureAnimationGroups.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include "BattleConstants.h"

#include <cstddef>
#include <functional>
#include <optional>

/// A battle creature animation cannot be shown without a death sequence (its dead frame is
/// copied from the last death frame) and a holding loop. Returns the first such empty group.
inline std::optional<ECreatureAnimType> missingRequiredCreatureAnimationGroup(
	const std::function<std::size_t(ECreatureAnimType)> & framesInGroup)
{
	for(const auto group : {ECreatureAnimType::DEATH, ECreatureAnimType::HOLDING})
		if(framesInGroup(group) == 0)
			return group;
	return std::nullopt;
}
