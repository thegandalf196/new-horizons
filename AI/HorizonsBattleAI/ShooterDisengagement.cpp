/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ShooterDisengagement.h"

#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/Unit.h"
#include <algorithm>

namespace horizonsCombat
{
namespace
{
/// The next volley is a full one but a round away, and the enemy moves in between.
constexpr double LATER_VOLLEY_WEIGHT = 0.5;
}

ShooterDisengagement::ShooterDisengagement(const CPlayerBattleCallback & battle, const battle::Unit & shooter)
	: view(battle)
	, shooter(shooter)
{
	isHeld = shooter.getPosition().isAvailable() && shooter.isShooter() && shooter.canShoot()
		&& !shooter.canShootBlocked() && battle.battleIsUnitBlocked(&shooter);
}

double ShooterDisengagement::laterVolley(BattleHex from, double shotValue)
{
	if(!isHeld || shotValue <= 0 || !from.isAvailable())
		return 0;
	if(!surveyed)
	{
		surveyed = true;
		const auto mark = [&](const BattleHexArray & beside)
		{
			for(const auto hex : beside)
				if(hex.isValid())
					contested.set(hex.toInt());
		};
		for(const auto * enemy : view.battleAliveUnits())
		{
			if(!enemy || !enemy->getPosition().isAvailable() || !enemy->canMove()
				|| !view.battleMatchActionController(&shooter, enemy) || !view.battleCanAttackUnitAction(enemy, &shooter))
				continue;
			mark(enemy->getSurroundingHexes());
			for(const auto landing : view.battleGetAvailableHexes(enemy, false))
				mark(enemy->getSurroundingHexes(landing));
		}
	}
	const auto & footprint = shooter.getHexes(from);
	if(std::any_of(footprint.begin(), footprint.end(), [&](BattleHex hex) { return hex.isValid() && contested.test(hex.toInt()); }))
		return 0;
	return LATER_VOLLEY_WEIGHT * shotValue;
}
}
