/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "DeploymentPlan.h"
#include "HeroActions.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"

namespace horizonsCombat
{
namespace
{
bool fights(const battle::Unit & unit)
{
	return unit.getPosition().isAvailable() && !unit.isInvincible() && !unit.hasBonusOfType(BonusType::SIEGE_WEAPON);
}

int nearestEnemy(BattleHex place, const battle::Units & enemies)
{
	int nearest = GameConstants::BFIELD_WIDTH;
	for(const auto * enemy : enemies)
		nearest = std::min(nearest, static_cast<int>(BattleHex::getDistance(place, enemy->getPosition())));
	return nearest;
}

/// The dearest enemy that can strike at the place in its first activation.
double pressure(BattleHex place, const battle::Units & enemies)
{
	double most = 0;
	for(const auto * enemy : enemies)
		if(!enemy->isShooter()
			&& BattleHex::getDistance(place, enemy->getPosition()) <= static_cast<int>(enemy->getMovementRange(0)) + 1)
			most = std::max(most, armyValue(*enemy));
	return most;
}

/// A friend that fights hand to hand, next to the shooter and nearer to the enemy, covers it.
bool covers(BattleHex guard, BattleHex shooter, const battle::Units & enemies)
{
	return BattleHex::getDistance(guard, shooter) <= 2 && nearestEnemy(guard, enemies) < nearestEnemy(shooter, enemies);
}

double shooterPlace(const CStack & unit, BattleHex place, const battle::Units & friends, const battle::Units & enemies)
{
	constexpr double DISTANCE = 0.015;
	constexpr double OUT_OF_RANGE = 0.06;
	constexpr double EXPOSED = 0.35;
	constexpr double COVER = 0.4;
	const int nearest = nearestEnemy(place, enemies);
	const int range = std::max<int>(1, unit.getShootingRangeDistance());
	double open = 1.0;
	for(const auto * guard : friends)
		if(guard != &unit && !guard->isShooter() && covers(guard->getPosition(), place, enemies))
			open *= 1.0 - COVER;
	const double strength = armyValue(unit);
	return strength * (DISTANCE * std::min(nearest, range) - OUT_OF_RANGE * std::max(0, nearest - range))
		- EXPOSED * open * std::min(strength, pressure(place, enemies));
}

double meleePlace(const CStack & unit, BattleHex place, const battle::Units & friends, const battle::Units & enemies)
{
	constexpr double ADVANCE = 0.025;
	constexpr double EXPOSED = 0.12;
	constexpr double GUARD = 0.10;
	const double strength = armyValue(unit);
	const int nearest = nearestEnemy(place, enemies);
	// Fast enough to strike early, or too slow to arrive before the enemy does. The stack's present
	// hex decides: judged by the new one, a step forward could turn a guard into a late attacker.
	const bool fast = nearestEnemy(unit.getPosition(), enemies) <= 2 * static_cast<int>(unit.getMovementRange(0));
	double guarded = 0;
	if(!fast)
		for(const auto * shooter : friends)
			if(shooter != &unit && shooter->isShooter() && covers(place, shooter->getPosition(), enemies))
				guarded = std::max(guarded, armyValue(*shooter));
	return -strength * ADVANCE * nearest * (fast ? 1.0 : 0.4) - EXPOSED * std::min(strength, pressure(place, enemies)) + GUARD * guarded;
}
}

std::optional<BattleAction> nextRelocation(const CPlayerBattleCallback & battle, const std::set<uint32_t> & settled)
{
	const auto side = battle.battleGetMySide();
	battle::Units friends;
	battle::Units enemies;
	for(const auto * unit : battle.battleAliveUnits())
		if(fights(*unit))
			(unit->unitSide() == side ? friends : enemies).push_back(unit);
	if(enemies.empty())
		return std::nullopt;

	std::optional<BattleAction> best;
	double gain = 0;
	for(const auto * entry : friends)
	{
		const auto * unit = battle.battleGetStackByID(entry->unitId());
		if(!unit || settled.contains(unit->unitId()))
			continue;
		const auto value = [&](BattleHex place)
		{
			return unit->isShooter() ? shooterPlace(*unit, place, friends, enemies) : meleePlace(*unit, place, friends, enemies);
		};
		const double current = value(unit->getPosition());
		for(const auto place : battle.battleGetAvailableHexes(unit, false))
		{
			if(place == unit->getPosition() || !battle.isInTacticRange(place, *unit))
				continue;
			const double improvement = value(place) - current;
			if(improvement > gain)
			{
				gain = improvement;
				best = BattleAction::makeMove(unit, place);
			}
		}
	}
	return best;
}
}
