/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "PathHazards.h"
#include "HeroActions.h"

#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/ReachabilityInfo.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/spells/SpellID.h"
#include <algorithm>
#include <vector>

namespace horizonsCombat
{
namespace
{
// Conservative floor as a share of the stack's AI value so even large stacks
// prefer walking around moats, Fire Walls, and visible traps when a safe route exists.
constexpr double MOAT_FLOOR_SHARE = 0.05;
constexpr double FIRE_WALL_FLOOR_SHARE = 0.05;
constexpr double LAND_MINE_FLOOR_SHARE = 0.08;
constexpr double QUICKSAND_FLOOR_SHARE = 0.10;
constexpr int64_t MOAT_ESTIMATE_HP = 70;
constexpr int64_t FIRE_WALL_ESTIMATE_HP = 50;
constexpr int64_t LAND_MINE_ESTIMATE_HP = 100;
}

PathHazards::PathHazards(const CPlayerBattleCallback & battle, const battle::Unit & mover, const ReachabilityInfo & reach)
	: mover(mover)
	, reach(reach)
	, armyValue(healthValue(mover, mover.getAvailableHealth()))
{
	if(!mover.getPosition().isAvailable())
		return;
	const auto side = mover.unitSide();
	const auto startTiles = mover.getHexes(mover.getPosition());
	const auto isStartTile = [&](BattleHex hex)
	{
		return std::find(startTiles.begin(), startTiles.end(), hex) != startTiles.end();
	};
	for(const auto & obstacle : battle.battleGetAllObstacles())
	{
		if(!obstacle || !obstacle->visibleForSide(side, false))
			continue;
		double cost = 0.0;
		if(obstacle->obstacleType == CObstacleInstance::MOAT)
		{
			cost = std::max(armyValue * MOAT_FLOOR_SHARE,
				healthValue(mover, std::min<int64_t>(mover.getAvailableHealth(), MOAT_ESTIMATE_HP)));
		}
		else if(obstacle->obstacleType == CObstacleInstance::SPELL_CREATED)
		{
			if(obstacle->ID == SpellID::FIRE_WALL)
				cost = std::max(armyValue * FIRE_WALL_FLOOR_SHARE,
					healthValue(mover, std::min<int64_t>(mover.getAvailableHealth(), FIRE_WALL_ESTIMATE_HP)));
			else if(obstacle->ID == SpellID::LAND_MINE)
				cost = std::max(armyValue * LAND_MINE_FLOOR_SHARE,
					healthValue(mover, std::min<int64_t>(mover.getAvailableHealth(), LAND_MINE_ESTIMATE_HP)));
			else if(obstacle->ID == SpellID::QUICKSAND)
				cost = armyValue * QUICKSAND_FLOOR_SHARE;
		}
		if(cost <= 0.0)
			continue;
		for(const auto hex : obstacle->getAffectedTiles())
			if(hex.isAvailable() && !isStartTile(hex))
				tileCost[hex.toInt()] += cost;
	}
}

double PathHazards::hexPenalty(BattleHex hex) const
{
	double total = 0.0;
	for(const auto tile : mover.getHexes(hex))
		if(tile.isAvailable())
			total += tileCost[tile.toInt()];
	return total;
}

double PathHazards::to(BattleHex destination) const
{
	if(!destination.isAvailable() || destination == mover.getPosition())
		return 0.0;
	if(reach.params.flying)
		return hexPenalty(destination);
	const auto start = mover.getPosition();
	double total = 0.0;
	BattleHex hex = destination;
	std::size_t steps = 0;
	while(hex.isValid() && hex != start && steps <= static_cast<std::size_t>(GameConstants::BFIELD_SIZE))
	{
		total += hexPenalty(hex);
		hex = reach.predecessors[hex.toInt()];
		++steps;
	}
	return total;
}
}
