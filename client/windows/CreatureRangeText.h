/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/ShootingRange.h"
#include "../../lib/constants/NumericConstants.h"

#include <string>

namespace creatureRangeText
{
/// The Range statistic: "8/4" (Maximum Range / Full-Strength Range), a single number when
/// the two are equal, "-" without a ranged attack; `unlimited` stands for a distance without a limit.
inline std::string format(const battle::ShootingRange & range, const std::string & unlimited)
{
	const auto distance = [&unlimited](int hexes)
	{
		return hexes >= GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE ? unlimited : std::to_string(hexes);
	};
	if(range.maximum <= 0)
		return "-";
	if(range.fullStrength >= range.maximum)
		return distance(range.maximum);
	return distance(range.maximum) + "/" + distance(range.fullStrength);
}
}
