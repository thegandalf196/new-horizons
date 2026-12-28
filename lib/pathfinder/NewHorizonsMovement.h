/*
 * NewHorizonsMovement.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../GameConstants.h"

#include <algorithm>
#include <cstdint>
#include <optional>

class CGHeroInstance;
class JsonNode;

namespace newHorizonsMovement
{
constexpr int BASE_DAILY_MOVEMENT = 200;
constexpr int ORTHOGONAL_STEP_COST = 10;
constexpr int DIAGONAL_STEP_COST = 14;
/// Flat amounts written for the original scale, where a straight step costs 100, are divided by this.
constexpr int ORIGINAL_SCALE_DIVISOR = 10;

/// An original-scale Movement amount on the New Horizons scale. The sign is kept and
/// a fraction counts as a full point, so an amount other than zero never disappears.
constexpr int fromOriginalScale(int amount)
{
	const std::int64_t magnitude = amount < 0 ? -static_cast<std::int64_t>(amount) : amount;
	const auto scaled = static_cast<int>((magnitude + ORIGINAL_SCALE_DIVISOR - 1) / ORIGINAL_SCALE_DIVISOR);
	return amount < 0 ? -scaled : scaled;
}

/// Read-only details for the current New Horizons daily Movement limit.
/// Bounds preserve BonusList semantics: lowerBound comes from INDEPENDENT_MAX,
/// while upperBound comes from INDEPENDENT_MIN.
struct DLL_LINKAGE DailyMovementBreakdown
{
	std::int64_t baseAdjustment = 0;
	std::int64_t percentageToBase = 0;
	std::int64_t percentageToAll = 0;
	std::int64_t flat = 0;
	std::int64_t levelGrowth = 0;
	std::optional<std::int64_t> lowerBound;
	std::optional<std::int64_t> upperBound;
	int limit = 0;
};

/// Builds the current-day land or sea limit breakdown from the hero's active
/// Movement bonuses. Legacy Movement rules do not have this breakdown.
DLL_LINKAGE std::optional<DailyMovementBreakdown> currentDailyMovementBreakdown(
	const CGHeroInstance * hero, bool water);

/// Optional captured dailyMovement policy. Absence keeps historical limits.
DLL_LINKAGE void validateDailyMovementRules(const JsonNode & development);
/// Flat capacity gained after level one, before existing percent-to-all bonuses.
DLL_LINKAGE std::int64_t levelMovementBonus(const JsonNode & development, std::uint32_t level);

/// Applies a percentage-to-base modifier and then a flat modifier to the
/// canonical daily movement pool. The percentage operation is deliberately
/// integer-only so authoritative refresh and pathfinder cannot disagree at
/// boundaries.
DLL_LINKAGE int maximumDailyMovement(std::int64_t percentage, std::int64_t flat = 0);

/// Fixed final sea embark/disembark cost: ceil(10% of the source-layer daily budget).
DLL_LINKAGE int rapidEmbarkationCost(int maximumDailyMovement);

/// Positive Pursuit March recovery, capped by missing current-layer daily Movement.
DLL_LINKAGE int pursuitMarchRestoration(int remainingMovement, int maximumDailyMovement);

/// Evaluates the BonusList-compatible movement stages: base value, percentage
/// to base, additive/flat value, then percentage to all.  The two-argument
/// overload above is the canonical shorthand for a 200-point base with no
/// percentage-to-all stage.
DLL_LINKAGE int maximumDailyMovement(std::int64_t baseValue,
	std::int64_t percentageToBase, std::int64_t percentageToAll, std::int64_t additive);

/// Whether an army pays the ordinary price for a terrain: its hero is at home there, or it has troops and all of them are.
/// The hero's own movement asks with everything the game knows, a forecast with what a player is shown.
template<typename Troops, typename IsNative>
bool terrainAffinity(bool heroNative, const Troops & troops, IsNative && troopNative)
{
	return heroNative || (!troops.empty() && std::all_of(troops.begin(), troops.end(), troopNative));
}

/// Returns the final cost of one adventure-map step. Terrain, road, and
/// special-travel multipliers are represented as exact rational constants and
/// rounded up only after all modifiers have been applied.
DLL_LINKAGE int stepCost(bool diagonal, bool terrainAffinity, bool desert, bool road,
	bool specialTravel = false, bool pathfinding = false, bool roadmaster = false, bool wayfarer = false);
}
