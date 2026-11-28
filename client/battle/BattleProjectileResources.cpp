/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleProjectileController.h"
#include "BattleInterface.h"
#include "BattleSiegeController.h"
#include "StormHeraldRangedPresentation.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsCreatureSpecialtyCapabilities.h"

const CCreature & BattleProjectileController::getShooter(const CStack * stack) const
{
	const CCreature * creature = stack->unitType();

	if(stormHeraldRangedPresentation::convertedAir(*owner.getBattle(), *stack))
		return *CreatureID(CreatureID::decode("core:stormElemental")).toCreature();

	if(newHorizonsCreatureSpecialtyCapabilities::stonecallerRanged(*stack))
		return *creature; // Specialty missile/pose data is scoped below; no Archer prototype fallback.

	if(stack->isTurret())
		creature = owner.siegeController->getTurretCreature(stack->initialPosition);

	if(creature->animation.missileFrameAngles.empty() && creature->animation.projectileRay.empty())
	{
		logAnim->error("Mod error: Creature '%s' on the Archer's tower is not a shooter. Mod should be fixed. Trying to use archer's data instead...", creature->getNameSingularTranslated());
		creature = CreatureID(CreatureID::ARCHER).toCreature();
	}

	return *creature;
}

bool BattleProjectileController::stackUsesRayProjectile(const CStack * stack) const
{
	return !newHorizonsCreatureSpecialtyCapabilities::stonecallerRanged(*stack)
		&& !getShooter(stack).animation.projectileRay.empty();
}

bool BattleProjectileController::stackUsesMissileProjectile(const CStack * stack) const
{
	return newHorizonsCreatureSpecialtyCapabilities::stonecallerRanged(*stack)
		|| !getShooter(stack).animation.projectileImageName.empty();
}
