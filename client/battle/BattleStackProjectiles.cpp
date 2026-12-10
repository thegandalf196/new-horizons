/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleProjectileController.h"
#include "BattleInterface.h"
#include "BattleStacksController.h"
#include "CreatureAnimation.h"
#include "DirectionalMissileFrames.h"
#include "render/CAnimation.h"
#include "../../lib/CStack.h"

namespace
{
ColorRGBA mutatedBroodRayColor(const ColorRGBA & original)
{
	const auto brightness = std::max({original.r, original.g, original.b});
	return ColorRGBA(brightness, brightness, static_cast<uint8_t>(brightness / 5), original.a);
}

std::vector<RayColor> obeliskGazeRayColors()
{
	return {
		{ColorRGBA(110, 155, 120, 255), ColorRGBA(110, 155, 120, 64)},
		{ColorRGBA(165, 215, 175, 255), ColorRGBA(165, 215, 175, 136)},
		{ColorRGBA(225, 245, 228, 255), ColorRGBA(225, 245, 228, 255)},
		{ColorRGBA(165, 215, 175, 255), ColorRGBA(165, 215, 175, 136)},
		{ColorRGBA(110, 155, 120, 255), ColorRGBA(110, 155, 120, 64)},
	};
}
}

void BattleProjectileController::createProjectile(const CStack * shooter, Point from, Point dest, bool focusMagicRanged, bool mutatedBroodReach, bool obeliskGaze)
{
	const CCreature & shooterInfo = focusMagicRanged ? *shooter->unitType() : getShooter(shooter);

	std::shared_ptr<ProjectileBase> projectile;
	if (!obeliskGaze && !focusMagicRanged && stackUsesRayProjectile(shooter) && stackUsesMissileProjectile(shooter))
	{
		logAnim->error("Mod error: Creature '%s' has both missile and ray projectiles configured. Mod should be fixed. Using ray projectile configuration...", shooterInfo.getNameSingularTranslated());
	}

	if(obeliskGaze)
	{
		auto rayProjectile = new ProjectileRay();
		projectile.reset(rayProjectile);
		rayProjectile->rayConfig = obeliskGazeRayColors();
		rayProjectile->linger    = 0.08f;
		rayProjectile->speed     = computeProjectileFlightTime(from, dest, AnimationControls::getRayProjectileSpeed());
	}
	else if(focusMagicRanged)
		projectile = createFocusMagicProjectile(from, dest);
	else if (stackUsesRayProjectile(shooter))
	{
		auto rayProjectile = new ProjectileRay();
		projectile.reset(rayProjectile);

		rayProjectile->rayConfig = shooterInfo.animation.projectileRay;
		if(mutatedBroodReach)
			for(auto & line : rayProjectile->rayConfig)
			{
				line.start = mutatedBroodRayColor(line.start);
				line.end = mutatedBroodRayColor(line.end);
			}
		rayProjectile->speed     = computeProjectileFlightTime(from, dest, AnimationControls::getRayProjectileSpeed());
	}
	else if (stackUsesMissileProjectile(shooter))
	{
		auto missileProjectile = new ProjectileMissile();
		missileProjectile->visibility.protectFirstRender();
		projectile.reset(missileProjectile);

		missileProjectile->animation = getProjectileImage(shooter);
		missileProjectile->framesPerAngle = directionalMissileFrames::phases(
			shooterInfo.animation.projectileFramesPerAngle, shooterInfo.animation.missileFrameAngles.size(),
			missileProjectile->animation->size(0));
		missileProjectile->reverse   = !owner.stacksController->facingRight(shooter);
		missileProjectile->frameNum  = computeProjectileFrameID(from, dest, shooter);
		missileProjectile->speed     = computeProjectileFlightTime(from, dest, AnimationControls::getProjectileSpeed());
	}


	projectile->from      = from;
	projectile->dest      = dest;
	projectile->shooterID = shooter->unitId();
	projectile->progress  = 0;
	projectile->playing   = false;

	projectiles.push_back(projectile);
}
