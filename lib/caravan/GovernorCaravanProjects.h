/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Caravan.h"
#include "../mapObjects/GovernorProjects.h"
#include "../pathfinder/CaravanRouting.h"

namespace newHorizonsGovernors
{
DLL_LINKAGE bool caravanProjectType(ProjectType type);
DLL_LINKAGE std::optional<ProjectQuote> caravanProjectQuote(const CGTownInstance & town, ProjectType type);
}

namespace caravans
{
/// Reserves into caller-owned staging storage. Estimates use a disposable copy.
DLL_LINKAGE void reserveGovernorDispatch(const CGameState & state, Journey & journey,
	GovernorDispatchState & reservations);
DLL_LINKAGE int governorDailyMovement(const CGameState & state, const Journey & journey);
/// On the map as `known` tells it: the game itself for a journey, the player's memory for an estimate.
DLL_LINKAGE std::optional<std::vector<CaravanRouteStep>> governorRoute(
	const CGameState & state, const Journey & journey, const IGameInfoCallback & known);
/// The route as the owner's team knows the map. An order is planned and accepted by it; the caravan then travels on
/// the present map.
DLL_LINKAGE std::optional<std::vector<CaravanRouteStep>> plannedRoute(const CGameState & state, const Journey & journey);
DLL_LINKAGE int governorTerrainCost(const CGameState & state, ObjectInstanceID sponsor,
	PlayerColor owner, int3 position, int original, int ordinary);
DLL_LINKAGE bool validGovernorJourney(const Journey & journey);
DLL_LINKAGE void validateGovernorDispatchState(const CGameState & state);
}
