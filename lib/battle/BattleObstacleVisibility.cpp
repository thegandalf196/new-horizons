/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "CObstacleInstance.h"
#include "KnownObstacles.h"

bool CBattleInfoEssentials::battleIsObstacleVisibleForSide(const CObstacleInstance & coi, BattleSide side) const
{
	RETURN_IF_NOT_BATTLE(false);
	return battleIsObstacleVisibleForSide(coi, side, side != BattleSide::ALL_KNOWING && battleHasNativeStack(side));
}

bool CBattleInfoEssentials::battleIsObstacleVisibleForSide(const CObstacleInstance & coi, BattleSide side, bool hasNativeStack)
{
	return side == BattleSide::ALL_KNOWING || coi.visibleForSide(side, hasNativeStack);
}

namespace knownObstacles
{
std::vector<std::shared_ptr<const CObstacleInstance>> all(const CBattleInfoCallback & battle, BattleSide actingSide)
{
	const bool playerView = battle.getPlayerID().has_value();
	if(playerView || (actingSide != BattleSide::ATTACKER && actingSide != BattleSide::DEFENDER))
		return battle.battleGetAllObstacles();
	return battle.battleGetAllObstacles(actingSide);
}

std::vector<std::shared_ptr<const CObstacleInstance>> on(const CBattleInfoCallback & battle, const BattleHex & hex, BattleSide actingSide)
{
	auto result = all(battle, actingSide);
	std::erase_if(result, [&](const auto & obstacle)
	{
		return !obstacle->getBlockedTiles().contains(hex) && !obstacle->getAffectedTiles().contains(hex);
	});
	return result;
}
}
