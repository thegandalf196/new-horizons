/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "NewHorizonsRangefinder.h"
#include "NewHorizonsCartEffects.h"
#include "Unit.h"
#include "BattleHexArray.h"
#include "../bonuses/IBonusBearer.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"
bool CBattleInfoCallback::battleHasDistancePenalty(const IBonusBearer * shooter, const BattleHex & shooterPosition, const BattleHex & destHex) const
{
	RETURN_IF_NOT_BATTLE(false);
	if(const auto penalty = newHorizonsRangefinder::distancePenalty(*shooter, shooterPosition, destHex, *this))
		return *penalty;
	if(const auto * unit = dynamic_cast<const battle::Unit *>(shooter))
	{
		if(unit->isTurret() || newHorizonsCartEffects::obeliskRangedGaze(*this, unit))
			return false;
	}

	const std::string cachingStrNoDistancePenalty = "type_NO_DISTANCE_PENALTY";
	static const auto selectorNoDistancePenalty = Selector::type()(BonusType::NO_DISTANCE_PENALTY);

	if(shooter->hasBonus(selectorNoDistancePenalty, cachingStrNoDistancePenalty))
		return false;

	int range = GameConstants::BATTLE_SHOOTING_PENALTY_DISTANCE;
	if(auto bonus = newHorizonsRangefinder::legalRangeBonus(*shooter))
		range = bonus->parameters ? bonus->parameters->toNumber() : (bonus->val + 1) / 2;

	if(const auto * target = battleGetUnitByPos(destHex, true))
	{
		// If any hex of target creature is within ceil(Range / 2), there is no penalty.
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
