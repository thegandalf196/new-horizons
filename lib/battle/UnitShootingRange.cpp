/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CUnitState.h"
#include "ShootingRange.h"
#include "NewHorizonsCreatureAbilitySuppression.h"
#include "NewHorizonsRangefinder.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"
namespace battle
{
/// Hexes from items; they lengthen a limited Range and leave an unlimited one alone.
static int addedShootingDistance(const IBonusBearer & shooter)
{
	return shooter.hasBonusOfType(BonusType::SHOOTING_RANGE) ? shooter.valOfBonuses(BonusType::SHOOTING_RANGE) : 0;
}

int maximumShootingDistance(const IBonusBearer & shooter)
{
	if(shooter.hasBonusOfType(BonusType::LIMITED_SHOOTING_RANGE))
		if(const auto bonus = newHorizonsRangefinder::legalRangeBonus(shooter))
			return std::clamp(bonus->val + addedShootingDistance(shooter), 1, static_cast<int>(GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE));
	return GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;
}

int penaltyFreeShootingDistance(const IBonusBearer & shooter)
{
	if(shooter.hasBonusOfType(BonusType::NO_DISTANCE_PENALTY))
		return GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;
	if(const auto range = newHorizonsRangefinder::fullDamageDistance(shooter))
		return *range;
	// Full damage within ceil(Range / 2) unless the Range names its own distance.
	if(const auto bonus = newHorizonsRangefinder::legalRangeBonus(shooter))
	{
		const int added = addedShootingDistance(shooter);
		return bonus->parameters ? bonus->parameters->toNumber() + (added + 1) / 2 : (bonus->val + added + 1) / 2;
	}
	return GameConstants::BATTLE_SHOOTING_PENALTY_DISTANCE;
}

ShootingRange shootingRange(const IBonusBearer & shooter, bool isShooter)
{
	if(!isShooter)
		return {};
	const int maximum = maximumShootingDistance(shooter);
	return {maximum, std::min(penaltyFreeShootingDistance(shooter), maximum)};
}

uint8_t CUnitState::getRangedFullDamageDistance() const
{
	if(!isShooter())
		return 0;
	if(isTurret())
		return GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;
	return static_cast<uint8_t>(std::min<int>(penaltyFreeShootingDistance(*this), getShootingRangeDistance()));
}

uint8_t CUnitState::getShootingRangeDistance() const
{
	if(!isShooter())
		return 0;
	if(isTurret())
		return GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE;
	return static_cast<uint8_t>(maximumShootingDistance(*this));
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
