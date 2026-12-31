/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SiegeTactics.h"

#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/ReachabilityInfo.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/entities/building/TownFortifications.h"
#include <algorithm>
#include <tuple>

namespace horizonsCombat
{
namespace
{
bool besieges(const CPlayerBattleCallback & battle, const battle::Unit & actor)
{
	return actor.unitSide() == BattleSide::ATTACKER && battle.battleGetFortifications().wallsHealth > 0;
}

/// Where the walls can be walked through.
BattleHexArray breaches(const CPlayerBattleCallback & battle)
{
	BattleHexArray result;
	if(battle.battleIsGatePassable())
		result.insert(battle.wallPartToBattleHex(EWallPart::GATE));
	for(const auto part : {EWallPart::OVER_GATE, EWallPart::BELOW_GATE, EWallPart::UPPER_WALL, EWallPart::BOTTOM_WALL})
		if(battle.battleGetWallState(part) == EWallState::DESTROYED)
			result.insert(battle.wallPartToBattleHex(part));
	return result;
}

bool inMoat(const CPlayerBattleCallback & battle, const battle::Unit & actor, BattleHex position)
{
	const auto & footprint = actor.getHexes(position);
	return std::any_of(footprint.begin(), footprint.end(), [&](BattleHex hex)
	{
		const auto obstacles = battle.battleGetAllObstaclesOnPos(hex, false);
		return std::any_of(obstacles.begin(), obstacles.end(), [](const auto & obstacle)
		{
			return obstacle->obstacleType == CObstacleInstance::MOAT;
		});
	});
}

bool canWalkToAnEnemy(const CPlayerBattleCallback & battle, const battle::Unit & actor, const ReachabilityInfo & reach)
{
	for(const auto * enemy : battle.battleAliveUnits())
		if(battle.battleMatchActionController(&actor, enemy) && enemy->getPosition().isAvailable()
			&& reach.distToNearestNeighbour(&actor, enemy) < ReachabilityInfo::INFINITE_DIST)
			return true;
	return false;
}
}

std::optional<EWallPart> catapultTarget(const CPlayerBattleCallback & battle)
{
	for(const auto part : {EWallPart::GATE, EWallPart::KEEP, EWallPart::UPPER_TOWER, EWallPart::BOTTOM_TOWER,
		EWallPart::OVER_GATE, EWallPart::BELOW_GATE, EWallPart::UPPER_WALL, EWallPart::BOTTOM_WALL})
	{
		if(part == EWallPart::GATE && battle.battleGetGateState() != EGateState::CLOSED)
			continue;
		if(battle.isWallPartAttackable(part))
			return part;
	}
	return std::nullopt;
}

std::optional<BattleAction> closeUpToTheWalls(const CPlayerBattleCallback & battle, const battle::Unit & actor,
	const ReachabilityInfo & reach, const BattleHexArray & destinations)
{
	const auto start = actor.getPosition();
	if(!besieges(battle, actor) || !start.isAvailable() || reach.params.flying || canWalkToAnEnemy(battle, actor, reach))
		return std::nullopt;
	auto goals = breaches(battle);
	if(goals.empty())
	{
		const auto gate = battle.isWallPartAttackable(EWallPart::GATE) ? std::optional(EWallPart::GATE) : catapultTarget(battle);
		if(!gate)
			return std::nullopt;
		goals.insert(battle.wallPartToBattleHex(*gate));
	}
	const auto away = [&](BattleHex hex)
	{
		int nearest = GameConstants::BFIELD_SIZE;
		for(const auto goal : goals)
			nearest = std::min(nearest, static_cast<int>(BattleHex::getDistance(hex, goal)));
		return nearest;
	};
	BattleHex best = start;
	auto bestRank = std::make_tuple(away(start), uint32_t{0});
	for(const auto hex : destinations)
	{
		if(!hex.isAvailable() || hex == start)
			continue;
		const auto rank = std::make_tuple(away(hex), static_cast<uint32_t>(reach.distances[hex.toInt()]));
		if(std::get<0>(rank) < std::get<0>(bestRank) || (best != start && rank < bestRank))
			if(!inMoat(battle, actor, hex))
			{
				best = hex;
				bestRank = rank;
			}
	}
	if(best == start)
		return std::nullopt;
	return BattleAction::makeMove(&actor, best);
}
}
