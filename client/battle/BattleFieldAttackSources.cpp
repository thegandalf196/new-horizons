/*
 * BattleFieldAttackSources.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "BattleFieldController.h"
#include "BattleInterface.h"
#include "BattleStacksController.h"

#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsSecretTunnel.h"

// Melee attack-source selection for the active stack: movement hexes plus
// Secret Tunnel sorties, the cursor's approach direction and its attack hex.
const BattleHexArray & BattleFieldController::getMeleeSourceHexes() const
{
	const auto * activeStack = owner.stacksController->getActiveStack();
	return meleeReachability.get(activeStack, [this, activeStack]
	{
		if(activeStack->hasMovedThisActivation())
			return getAvailableHexes();
		return newHorizonsSecretTunnel::meleeSources(*owner.getBattle(), *activeStack, getAvailableHexes());
	});
}

BattleHex::EDir BattleFieldController::selectAttackDirection(const BattleHex & myNumber, bool includeSorties) const
{
	auto attacker = owner.stacksController->getActiveStack();
	assert(attacker);
	const auto & availableHexes = includeSorties ? getMeleeSourceHexes() : getAvailableHexes();

	// When the target is pointed at through the battle queue there is no meaningful mouse
	// position on the battlefield to derive an approach direction from, so the raw cursor
	// position would always yield the same corner. Instead, pretend the cursor sits on the
	// attacker: the nearest-test-point logic below then selects the attack-from hex closest
	// to the attacker, which is what a player usually wants when simply saying "attack that
	// stack".
	Point originPoint = currentAttackOriginPoint;
	if(!pos.isInside(originPoint) && getQueueHoveredStack() != nullptr)
		originPoint = hexPositionAbsolute(attacker->getPosition()).center();

	const BattleHexArray & neighbours = myNumber.getAllNeighbouringTiles();
	// For each valid direction, select position to test against
	std::array<Point, 8> testPoint;
	testPoint.fill(Point::makeInvalid());

	for (size_t i = 0; i < 6; ++i)
		if (owner.getBattle()->battleCanAttackHex(availableHexes, attacker, myNumber, BattleHex::EDir(i)))
			testPoint[i] = hexPositionAbsolute(neighbours[i]).center();

	// For bottom/top directions select central point, but move it a bit away from true center to reduce zones allocated to them
	if (owner.getBattle()->battleCanAttackHex(availableHexes, attacker, myNumber, BattleHex::EDir(6)))
		testPoint[6] = (hexPositionAbsolute(neighbours[0]).center() + hexPositionAbsolute(neighbours[1]).center()) / 2 + Point(0, -5);

	if (owner.getBattle()->battleCanAttackHex(availableHexes, attacker, myNumber, BattleHex::EDir(7)))
		testPoint[7] = (hexPositionAbsolute(neighbours[3]).center() + hexPositionAbsolute(neighbours[4]).center()) / 2 + Point(0,  5);

	// Compute distance between tested position & cursor position and pick nearest
	int nearestDistance = std::numeric_limits<int>::max();
	size_t nearest = -1;

	for (size_t i = 0; i < 8; ++i)
	{
		if (testPoint[i].isValid())
		{
			int distance = (testPoint[i].y - originPoint.y)*(testPoint[i].y - originPoint.y) + (testPoint[i].x - originPoint.x)*(testPoint[i].x - originPoint.x);
			if (nearest == -1 || distance < nearestDistance)
			{
				nearestDistance = distance;
				nearest = i;
			}
		}
	}

	if (nearest == -1)
		// Zero available tiles to attack from
		logGlobal->error("Error: cannot find a hex to attack hex %d from!", myNumber);
	return BattleHex::EDir(nearest);
}

BattleHex BattleFieldController::findAttackFromHex(const CStack * attacker, const BattleHex & targetHex, bool allowLongWeapon) const
{
	if(!attacker || !targetHex.isValid())
		return BattleHex::INVALID;

	const auto preferredDirection = selectAttackDirection(targetHex);
	BattleHex attackFromHex = owner.getBattle()->fromWhichHexAttack(attacker, targetHex, preferredDirection, allowLongWeapon);

	if(attackFromHex.isValid())
		return attackFromHex;

	for(int direction = 0; direction < 8; ++direction)
	{
		attackFromHex = owner.getBattle()->fromWhichHexAttack(attacker, targetHex, static_cast<BattleHex::EDir>(direction), allowLongWeapon);
		if(attackFromHex.isValid())
			return attackFromHex;
	}

	return BattleHex::INVALID;
}
