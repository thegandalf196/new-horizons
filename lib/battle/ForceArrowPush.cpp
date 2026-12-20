/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ForceArrowPush.h"
#include "BattleDisplacementCause.h"
#include "CBattleInfoCallback.h"
#include "Unit.h"
#include <cmath>
#include <utility>

namespace newHorizonsCartEffects
{
namespace
{
std::pair<double, double> hexCoords(BattleHex hex)
{
	const double x = static_cast<double>(hex.getX()) + (hex.getY() % 2 == 0 ? 0.5 : 0.0);
	const double y = static_cast<double>(hex.getY()) * 0.8660254037844386;
	return {x, y};
}

double distanceSq(std::pair<double, double> a, std::pair<double, double> b)
{
	const double dx = a.first - b.first;
	const double dy = a.second - b.second;
	return dx * dx + dy * dy;
}
}

std::optional<BattleHex> forceArrowPushDestination(const CBattleInfoCallback & battle,
	const battle::Unit & shooter, const battle::Unit & target, int maxSteps)
{
	if(maxSteps <= 0 || !target.alive() || target.isGhost())
		return std::nullopt;
	const BattleHex shooterHex = shooter.getPosition();
	const BattleHex startHex = target.getPosition();
	if(!shooterHex.isAvailable() || !startHex.isAvailable() || shooterHex == startHex)
		return std::nullopt;
	if(battle.battleIsForcedDisplacementImmune(&target, BattleDisplacementCause::NON_MAGICAL))
		return std::nullopt;

	const auto shooterPt = hexCoords(shooterHex);
	const auto startPt = hexCoords(startHex);
	const double dx = startPt.first - shooterPt.first;
	const double dy = startPt.second - shooterPt.second;
	const double len = std::hypot(dx, dy);
	if(len <= 1e-6)
		return std::nullopt;
	const double ux = dx / len;
	const double uy = dy / len;

	BattleHex current = startHex;
	for(int step = 0; step < maxSteps; ++step)
	{
		const auto curPt = hexCoords(current);
		const double curDistSq = distanceSq(curPt, shooterPt);
		BattleHex bestNext = BattleHex::INVALID;
		double bestDot = 0.25;
		double bestDistSq = curDistSq;

		for(const auto candidate : current.getNeighbouringTiles())
		{
			if(!candidate.isAvailable())
				continue;
			const auto candPt = hexCoords(candidate);
			const double stepDx = candPt.first - curPt.first;
			const double stepDy = candPt.second - curPt.second;
			const double stepLen = std::hypot(stepDx, stepDy);
			if(stepLen <= 1e-6)
				continue;
			const double dot = (stepDx * ux + stepDy * uy) / stepLen;
			const double candDistSq = distanceSq(candPt, shooterPt);
			if(candDistSq <= curDistSq + 1e-6 || dot <= 0.25)
				continue;
			const bool better = !bestNext.isValid()
				|| dot > bestDot + 1e-6
				|| (std::abs(dot - bestDot) <= 1e-6 && candDistSq > bestDistSq + 1e-6)
				|| (std::abs(dot - bestDot) <= 1e-6 && std::abs(candDistSq - bestDistSq) <= 1e-6 && candidate.toInt() < bestNext.toInt());
			if(better)
			{
				bestNext = candidate;
				bestDot = dot;
				bestDistSq = candDistSq;
			}
		}

		if(!bestNext.isValid())
			break;
		if(battle.battleHasPenaltyOnLine(current, bestNext, true, false))
			break;
		if(!battle.battleCanForciblyDisplace(&target, bestNext, BattleDisplacementCause::NON_MAGICAL))
			break;
		current = bestNext;
	}

	return current != startHex ? std::optional{current} : std::nullopt;
}
}
