/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>

/// The one rounding of every change of a spell's Mana cost by a percentage.
namespace spellCostDiscount
{
/// From this cost on a reduction always takes off at least 1 Mana. Below it a small
/// reduction may round to nothing, because 1 Mana would be a third of the price or more.
inline constexpr int64_t CHEAPEST_ALWAYS_REDUCED = 3;

/// The cost at so many percent of the given one: rounded to the nearest whole Mana, never
/// below 1. A free spell stays free.
inline int32_t apply(int64_t cost, int64_t percent)
{
	if(cost <= 0 || percent == 100)
		return static_cast<int32_t>(std::clamp<int64_t>(cost, 0, std::numeric_limits<int32_t>::max()));
	int64_t result = (cost * percent + 50) / 100;
	if(percent < 100 && cost >= CHEAPEST_ALWAYS_REDUCED)
		result = std::min(result, cost - 1);
	return static_cast<int32_t>(std::clamp<int64_t>(result, 1, std::numeric_limits<int32_t>::max()));
}
}
