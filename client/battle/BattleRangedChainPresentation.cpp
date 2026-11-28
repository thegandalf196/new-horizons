/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleAnimationClasses.h"
#include "BattleInterface.h"
#include "BattleProjectileController.h"
#include "BattleStacksController.h"
#include "../../lib/CStack.h"

namespace
{
class RangedChainHopAnimation final : public BattleAnimation
{
	const CStack * shooter;
	Point origin;
	Point target;

	bool init() override
	{
		owner.projectilesController->createRangedChainHop(shooter, origin, target);
		owner.projectilesController->emitStackProjectile(shooter);
		return true;
	}

public:
	RangedChainHopAnimation(BattleInterface & owner, const CStack * shooter, Point origin, Point target)
		: BattleAnimation(owner), shooter(shooter), origin(origin), target(target)
	{
	}

	void tick(uint32_t) override
	{
		if(owner.projectilesController->hasActiveProjectile(shooter, false))
			return;
		owner.executeAnimationStage(EAnimationEvents::HIT);
		delete this;
	}
};
}

bool BattleStacksController::stageRangedChainHop(const StackAttackInfo & info)
{
	if(info.rangedChainOrigin == BattleHex::INVALID)
		return false;
	const auto origin = getStackPositionAtHex(info.rangedChainOrigin, nullptr) + Point(225, 225);
	const auto target = getStackPositionAtHex(info.tile, info.defender) + Point(225, 225);
	owner.addToAnimationStage(EAnimationEvents::ATTACK, [this, shooter = info.attacker, origin, target]()
	{
		addNewAnim(new RangedChainHopAnimation(owner, shooter, origin, target));
	});
	return true;
}

void BattleProjectileController::createRangedChainHop(const CStack * shooter, Point from, Point dest)
{
	createProjectile(shooter, from, dest);
	// The original shooter retains its pose. A hop can travel in either direction.
	if(const auto missile = std::dynamic_pointer_cast<ProjectileMissile>(projectiles.back()))
		missile->reverse = dest.x < from.x;
}
