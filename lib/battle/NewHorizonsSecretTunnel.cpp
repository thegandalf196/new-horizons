/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSecretTunnel.h"

#include "BattleMovementQuery.h"
#include "CBattleInfoCallback.h"
#include "CObstacleInstance.h"
#include "CUnitState.h"
#include "NewHorizonsDreadCavalry.h"
#include "Unit.h"
#include "../bonuses/BonusEnum.h"
#include "../entities/building/TownFortifications.h"
#include "../mapObjects/CGTownInstance.h"

namespace
{
// One wall hex per battlefield row, matching CBattleInfoCallback's siege layout.
constexpr std::array<si16, GameConstants::BFIELD_HEIGHT> secretTunnelWallLine{12, 29, 45, 62, 78, 96, 112, 130, 147, 165, 182};

int secretTunnelWallColumn(const BattleHex & hex)
{
	return BattleHex(secretTunnelWallLine.at(static_cast<size_t>(hex.getY()))).getX();
}

bool secretTunnelTransit(const BattleHex & hex)
{
	return hex.isAvailable() && (hex.getX() == secretTunnelWallColumn(hex) || hex == BattleHex::GATE_OUTER);
}

template<typename Predicate>
bool secretTunnelFootprint(const battle::Unit & unit, const BattleHex & position, Predicate && predicate)
{
	if(!position.isAvailable())
		return false;
	const auto & footprint = unit.getHexes(position);
	return !footprint.empty() && std::ranges::all_of(footprint, [&](const BattleHex & hex)
	{
		return hex.isAvailable() && predicate(hex);
	});
}

/// Tunnel paths: wall line and gate are transit-only and the moat never stops the
/// stack. Living stacks and every other stopping obstacle still block as usual.
struct SecretTunnelWorld
{
	AccessibilityInfo endpoints;
	BattleHexArray stoppers;
	battle::MovementPaths paths;
};

SecretTunnelWorld solveSecretTunnel(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	SecretTunnelWorld world;
	// Same mover parameters (perspective, Passing Lines) as the stack's ordinary movement.
	const auto params = battle.getReachability(&unit).params;

	world.endpoints = battle.getAccessibility(unit.getHexes());
	auto transit = world.endpoints;
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex hex(static_cast<si16>(index));
		if(secretTunnelTransit(hex) && transit[index] != EAccessibility::ALIVE_STACK && !transit.isDemonicGateReserved(hex))
			transit[index] = EAccessibility::ACCESSIBLE;
	}

	BattleHexArray tunnelStoppers;
	std::array<std::int32_t, GameConstants::BFIELD_SIZE> movementCosts{};
	for(const auto & obstacle : battle.battleGetAllObstacles(params.perspective))
	{
		if(!battle.battleIsObstacleVisibleForSide(*obstacle, params.perspective))
			continue;
		const bool moat = obstacle->obstacleType == CObstacleInstance::MOAT;
		for(const auto & hex : obstacle->getStoppingTile())
		{
			// A lowered or destroyed drawbridge covers the moat hex beneath it.
			if(!moat || hex != BattleHex::GATE_BRIDGE || !battle.battleIsGatePassable())
				world.stoppers.insert(hex);
			if(!moat)
				tunnelStoppers.insert(hex);
		}
		const auto * spellObstacle = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
		if(!spellObstacle || spellObstacle->turnsRemaining == 0 || spellObstacle->movementCost <= 0)
			continue;
		for(const auto & hex : spellObstacle->getAffectedTiles())
			if(hex.isValid())
				movementCosts[hex.toInt()] = std::max(movementCosts[hex.toInt()], spellObstacle->movementCost);
	}
	world.paths = battle::solveMovementDirect(transit, params, tunnelStoppers, EGateState::NONE, movementCosts);
	return world;
}

std::optional<int> secretTunnelSourceDistance(const SecretTunnelWorld & world, const battle::Unit & unit, const BattleHex & hex)
{
	if(!hex.isAvailable())
		return std::nullopt;
	const auto distance = world.paths.distances[hex.toInt()];
	if(distance > static_cast<uint32_t>(std::max<int32_t>(0, unit.getMovementRange(0))))
		return std::nullopt;
	if(!newHorizonsSecretTunnel::outsideWalls(unit, hex)
		|| !world.endpoints.accessibleForMovementEndpoint(hex, unit.doubleWide(), unit.unitSide()))
		return std::nullopt;
	// A sortie may not strike from a stopping obstacle, the moat included.
	const auto & footprint = unit.getHexes(hex);
	if(std::ranges::any_of(footprint, [&](const BattleHex & occupied) { return world.stoppers.contains(occupied); }))
		return std::nullopt;
	return static_cast<int>(distance);
}
}

namespace newHorizonsSecretTunnel
{
bool outsideWalls(const battle::Unit & unit, const BattleHex & position)
{
	return secretTunnelFootprint(unit, position, [](const BattleHex & hex) { return hex.getX() < secretTunnelWallColumn(hex); });
}

bool insideWalls(const battle::Unit & unit, const BattleHex & position)
{
	return secretTunnelFootprint(unit, position, [](const BattleHex & hex) { return hex.getX() >= secretTunnelWallColumn(hex); });
}

bool hasTunnelAccess(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	const auto * town = battle.battleGetDefendedTown();
	if(!town || battle.battleGetFortifications().wallsHealth <= 0 || !town->hasBonusOfType(BonusType::SIEGE_SORTIE))
		return false;
	if(unit.unitSide() != BattleSide::DEFENDER
		|| battle.playerToSide(battle.battleGetActionController(&unit)) != BattleSide::DEFENDER)
		return false;
	return unit.alive() && !unit.isGhost() && !unit.isTurret() && unit.isMeleeAttacker() && !unit.isShooter()
		&& !unit.hasBonusOfType(BonusType::FLYING);
}

bool canSortie(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	if(!hasTunnelAccess(battle, unit) || !insideWalls(unit, unit.getPosition())
		|| !unit.canMove() || unit.getMovementRange(0) <= 0 || newHorizonsDreadCavalry::hasRawPending(&unit))
		return false;
	const auto * state = dynamic_cast<const battle::CUnitState *>(&unit);
	return !state || state->pursuitMovementRemaining <= 0;
}

std::optional<int> sortieDistance(const CBattleInfoCallback & battle, const battle::Unit & unit, const BattleHex & attackFrom)
{
	if(!attackFrom.isAvailable() || !outsideWalls(unit, attackFrom) || !canSortie(battle, unit))
		return std::nullopt;
	return secretTunnelSourceDistance(solveSecretTunnel(battle, unit), unit, attackFrom);
}

BattleHexArray sortieSources(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	BattleHexArray result;
	if(!canSortie(battle, unit))
		return result;
	const auto world = solveSecretTunnel(battle, unit);
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
		if(secretTunnelSourceDistance(world, unit, BattleHex(static_cast<si16>(index))))
			result.insert(BattleHex(static_cast<si16>(index)));
	return result;
}

BattleHexArray meleeSources(const CBattleInfoCallback & battle, const battle::Unit & unit, const BattleHexArray & available)
{
	auto result = available;
	result.insert(sortieSources(battle, unit));
	return result;
}

bool returnsFrom(const CBattleInfoCallback & battle, const battle::Unit & unit, const BattleHex & start)
{
	return start.isAvailable() && hasTunnelAccess(battle, unit)
		&& insideWalls(unit, start) && outsideWalls(unit, unit.getPosition());
}
}
