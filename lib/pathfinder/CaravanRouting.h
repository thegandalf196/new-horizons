/*
 * CaravanRouting.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../int3.h"

#include <optional>
#include <span>
#include <vector>

class CGameState;
class IGameInfoCallback;

struct CaravanRouteStep
{
	int3 position;
	int cost;
};

/// Validates the route on the present map, or on the map as `known` tells it. The steps exclude the origin and include the destination.
DLL_LINKAGE std::optional<std::vector<CaravanRouteStep>> findCaravanRoute(
	const CGameState & gameState, PlayerColor owner, int3 from, int3 to, int dailyMovement,
	ObjectInstanceID governorSponsor = ObjectInstanceID::NONE, const IGameInfoCallback * known = nullptr);

/// Counts daily allowances needed to complete a route without splitting a step across turns.
DLL_LINKAGE int estimateCaravanRouteDays(std::span<const CaravanRouteStep> route, int dailyMovement);
