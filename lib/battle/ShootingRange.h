/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class IBonusBearer;

namespace battle
{
/// A shooter's Range: the farthest hex it may shoot at and the farthest at which
/// its shot has no distance penalty. Both are zero without a ranged attack;
/// GameConstants::BATTLE_SHOOTING_RANGE_DISTANCE means no limit.
struct ShootingRange
{
	int maximum = 0;
	int fullStrength = 0;
	bool operator==(const ShootingRange &) const = default;
};

/// The legal Range from the shooter's bonuses alone.
DLL_LINKAGE int maximumShootingDistance(const IBonusBearer & shooter);
/// The distance up to which a shot has no distance penalty, from the shooter's bonuses alone.
DLL_LINKAGE int penaltyFreeShootingDistance(const IBonusBearer & shooter);
/// The Range of a creature or army stack outside battle.
DLL_LINKAGE ShootingRange shootingRange(const IBonusBearer & shooter, bool isShooter);
}
