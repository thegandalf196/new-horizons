/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "NewHorizonsRangefinder.h"
#include "NewHorizonsCartEffects.h"
#include "ShootingRange.h"
#include "Unit.h"
#include "BattleHexArray.h"
#include "../bonuses/IBonusBearer.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"
int CBattleInfoCallback::battlePenaltyFreeDistance(const IBonusBearer * shooter) const
{
	// A Rangefinder envelope governs the shooter's own distance before turrets and the Obelisk gaze;
	// penaltyFreeShootingDistance applies it after No Distance Penalty.
	if(!newHorizonsRangefinder::fullDamageDistance(*shooter))
		if(const auto * unit = dynamic_cast<const battle::Unit *>(shooter))
			if(unit->isTurret() || newHorizonsCartEffects::obeliskRangedGaze(*this, unit))
				return GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;
	return battle::penaltyFreeShootingDistance(*shooter);
}

battle::ShootingRange CBattleInfoCallback::battleShootingRange(const battle::Unit * shooter) const
{
	RETURN_IF_NOT_BATTLE({});
	if(!shooter || !shooter->isShooter())
		return {};
	const int maximum = shooter->isTurret() ? GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE
		: battle::maximumShootingDistance(*shooter);
	return {maximum, std::min(battlePenaltyFreeDistance(shooter), maximum)};
}

bool CBattleInfoCallback::battleHasDistancePenalty(const IBonusBearer * shooter, const BattleHex & shooterPosition, const BattleHex & destHex) const
{
	RETURN_IF_NOT_BATTLE(false);
	const int range = battlePenaltyFreeDistance(shooter);

	if(const auto * target = battleGetUnitByPos(destHex, true))
	{
		// If any hex of target creature is within the penalty-free distance, there is no penalty.
		if(isEnemyUnitWithinSpecifiedRange(shooterPosition, target, range))
			return false;
	}
	else
	{
		if(BattleHex::getDistance(shooterPosition, destHex) <= range)
			return false;
	}

	return true;
}

bool CBattleInfoCallback::isEnemyUnitWithinSpecifiedRange(const BattleHex & attackerPosition, const battle::Unit * defenderUnit, unsigned int range) const
{
	for(const auto & hex : defenderUnit->getHexes())
		if(BattleHex::getDistance(attackerPosition, hex) <= range)
			return true;

	return false;
}

bool CBattleInfoCallback::isHexWithinSpecifiedRange(const BattleHex & attackerPosition, const BattleHex & targetPosition, unsigned int range) const
{
	if(BattleHex::getDistance(attackerPosition, targetPosition) <= range)
		return true;

	return false;
}
