/*
 * NewHorizonsMovement.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsMovement.h"
#include "../entities/hero/NewHorizonsRuleValidation.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace newHorizonsMovement
{
void validateDailyMovementRules(const JsonNode & development)
{
	if(!development.isStruct() || !development.Struct().contains("dailyMovement"))
		return;
	using newHorizonsHeroes::detail::fields;
	using newHorizonsHeroes::detail::integer;
	using newHorizonsHeroes::detail::require;
	const auto & policy = development["dailyMovement"];
	fields(policy, {"version", "pointsPerLevel"});
	require(integer(policy["version"], 1, 1), "daily Movement version");
	require(integer(policy["pointsPerLevel"], 0, 1000), "daily Movement points per level");
}

std::int64_t levelMovementBonus(const JsonNode & development, const std::uint32_t level)
{
	validateDailyMovementRules(development);
	if(level <= 1 || !development.isStruct() || !development.Struct().contains("dailyMovement"))
		return 0;
	return static_cast<std::int64_t>(level - 1) * development["dailyMovement"]["pointsPerLevel"].Integer();
}

int rapidEmbarkationCost(int maximumDailyMovement)
{
	if(maximumDailyMovement <= 0)
		return 0;
	return maximumDailyMovement / 10 + (maximumDailyMovement % 10 != 0 ? 1 : 0);
}

int pursuitMarchRestoration(int remainingMovement, int maximumDailyMovement)
{
	if(remainingMovement < 0 || maximumDailyMovement <= 0 || remainingMovement >= maximumDailyMovement)
		return 0;
	return std::min(maximumDailyMovement / 10, maximumDailyMovement - remainingMovement);
}

namespace
{
int ceilRational(const int64_t numerator, const int64_t denominator)
{
	if(numerator < 0 || denominator <= 0)
		throw std::invalid_argument("Invalid New Horizons movement rational");
	const auto value = (numerator + denominator - 1) / denominator;
	return static_cast<int>(std::min<int64_t>(value, std::numeric_limits<int>::max()));
}

int64_t movementSaturatingAdd(const int64_t lhs, const int64_t rhs)
{
	if(rhs > 0 && lhs > std::numeric_limits<int64_t>::max() - rhs)
		return std::numeric_limits<int64_t>::max();
	if(rhs < 0 && lhs < std::numeric_limits<int64_t>::min() - rhs)
		return std::numeric_limits<int64_t>::min();
	return lhs + rhs;
}

int64_t movementSaturatingMultiply(const int64_t lhs, const int64_t rhs)
{
	if(lhs == 0 || rhs == 0)
		return 0;
	if(lhs == -1 && rhs == std::numeric_limits<int64_t>::min())
		return std::numeric_limits<int64_t>::max();
	if(rhs == -1 && lhs == std::numeric_limits<int64_t>::min())
		return std::numeric_limits<int64_t>::max();

	if(lhs > 0)
	{
		if(rhs > 0 && lhs > std::numeric_limits<int64_t>::max() / rhs)
			return std::numeric_limits<int64_t>::max();
		if(rhs < 0 && rhs < std::numeric_limits<int64_t>::min() / lhs)
			return std::numeric_limits<int64_t>::min();
	}
	else
	{
		if(rhs > 0 && lhs < std::numeric_limits<int64_t>::min() / rhs)
			return std::numeric_limits<int64_t>::min();
		if(rhs < 0 && lhs < std::numeric_limits<int64_t>::max() / rhs)
			return std::numeric_limits<int64_t>::max();
	}
	return lhs * rhs;
}

int64_t applyPercentageRoundDown(const int64_t base, const int64_t percentage)
{
	const int64_t factor = movementSaturatingAdd(100, percentage);
	return movementSaturatingMultiply(base, factor) / 100;
}
}

int maximumDailyMovement(const int64_t percentage, const int64_t flat)
{
	return maximumDailyMovement(BASE_DAILY_MOVEMENT, percentage, 0, flat);
}

int maximumDailyMovement(const int64_t baseValue, const int64_t percentageToBase,
	const int64_t percentageToAll, const int64_t additive)
{
	// BonusList values are authored as ints, but source/target modifiers and
	// several stacked effects are accumulated before this helper is called.
	// Keep that accumulation wide and saturate only when the final public int
	// movement pool is produced.  Percentages below -100 naturally floor a
	// positive base at zero; there is no arbitrary authoring-range rejection.
	int64_t total = applyPercentageRoundDown(baseValue, percentageToBase);
	total = movementSaturatingAdd(total, additive);
	total = applyPercentageRoundDown(total, percentageToAll);
	return static_cast<int>(std::clamp<int64_t>(total, 0, std::numeric_limits<int>::max()));
}

int stepCost(const bool diagonal, const bool terrainAffinity, const bool desert, const bool road,
	const bool specialTravel, const bool pathfinding, const bool roadmaster, const bool wayfarer)
{
	const int base = diagonal ? DIAGONAL_STEP_COST : ORTHOGONAL_STEP_COST;

	// Non-native terrain is 7/5, desert/sand is 9/5, and roads reduce the
	// already terrain-adjusted result by 33% (67/100).  A hero/army with
	// terrain affinity is ordinary terrain even when the tile is sand; the
	// default faction data contains no sand-native faction, while scenarios can
	// explicitly provide one through the normal native-terrain data.
	// Pathfinding halves only the surcharge: 40% becomes 20%, 80% becomes 40%.
	int terrainNumerator = terrainAffinity ? 5 : 5 + (desert ? 4 : 2) / (pathfinding ? 2 : 1);
	int terrainDenominator = 5;
	if(wayfarer && terrainNumerator * 4 > terrainDenominator * 5)
	{
		// Cap the terrain multiplier at 125% after Pathfinding has reduced its
		// surcharge. Keep it rational so roads and travel modes still participate
		// in the same final ceiling.
		terrainNumerator = 5;
		terrainDenominator = 4;
	}
	int roadNumerator = road ? 67 : 1;
	int roadDenominator = road ? 100 : 1;
	if(road && roadmaster)
	{
		// Roadmaster reduces the already discounted normal road factor by a
		// further 25%: 67/100 * 3/4 = 201/400.
		roadNumerator *= 3;
		roadDenominator *= 4;
	}
	const int travelNumerator = specialTravel ? 3 : 1;
	const int travelDenominator = specialTravel ? 2 : 1;

	return ceilRational(static_cast<int64_t>(base) * terrainNumerator * roadNumerator * travelNumerator,
		static_cast<int64_t>(terrainDenominator) * roadDenominator * travelDenominator);
}
}
