/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CUnitState.h"
#include "NewHorizonsCreatureAbilitySuppression.h"
#include "NewHorizonsRangefinder.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"
namespace battle
{
uint8_t CUnitState::getRangedFullDamageDistance() const
{
	if(!isShooter())
		return 0;
	if(isTurret())
		return GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;
	const uint8_t maxRange = getShootingRangeDistance();
	if(hasBonusOfType(BonusType::NO_DISTANCE_PENALTY))
		return maxRange;
	if(const auto range = newHorizonsRangefinder::fullDamageDistance(*this))
		return std::min<uint8_t>(static_cast<uint8_t>(*range), maxRange);

	if(auto bonus = newHorizonsRangefinder::legalRangeBonus(*this))
	{
		if(bonus->parameters)
			return static_cast<uint8_t>(bonus->parameters->toNumber());
		return static_cast<uint8_t>((bonus->val + 1) / 2);
	}

	return GameConstants::BATTLE_SHOOTING_PENALTY_DISTANCE;
}

uint8_t CUnitState::getShootingRangeDistance() const
{
	if(!isShooter())
		return 0;
	if(isTurret())
		return GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;

	uint8_t shootingRangeDistance = GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;

	if(hasBonusOfType(BonusType::LIMITED_SHOOTING_RANGE))
	{
		auto bonus = newHorizonsRangefinder::legalRangeBonus(*this);
		if(bonus != nullptr)
			shootingRangeDistance = static_cast<uint8_t>(bonus->val);
	}

	return shootingRangeDistance;
}

bool CUnitState::canShoot() const
{
	return !isNewHorizonsFrozen() && !hasBonusOfType(BonusType::CANNOT_SHOOT)
		&& newHorizonsCreatureAbilitySuppression::suppressionLevel(*this) == 0
		&& shots.canUse(1)
		&& bonusCache.getBonusValue(UnitBonusValuesProxy::FORGETFULL) < 100; //100% forgetfulness disables shooting
}

bool CUnitState::isShooter() const
{
	return shots.total() > 0 && !hasBonusOfType(BonusType::CANNOT_SHOOT);
}


}
