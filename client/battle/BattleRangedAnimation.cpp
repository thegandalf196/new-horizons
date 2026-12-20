/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleAnimationClasses.h"
#include "BattleInterface.h"
#include "BattleProjectileController.h"
#include "BattleStacksController.h"
#include "CreatureAnimation.h"
#include "ThunarRangedPresentation.h"
#include "StormHeraldRangedPresentation.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/NewHorizonsCreatureSpecialtyCapabilities.h"

namespace
{
ECreatureAnimType shootingGroup(const CBattleInfoCallback & callback, const CStack & stack, const CreatureAnimation & animation, ECreatureAnimType requested, bool focusConverted, bool obeliskGaze)
{
	if(obeliskGaze)
	{
		const auto attack = requested == ECreatureAnimType::SHOOT_UP ? ECreatureAnimType::ATTACK_UP
			: requested == ECreatureAnimType::SHOOT_DOWN ? ECreatureAnimType::ATTACK_DOWN : ECreatureAnimType::ATTACK_FRONT;
		return animation.framesInGroup(attack) != 0 ? attack : ECreatureAnimType::ATTACK_FRONT;
	}
	const auto stormGroup = stormHeraldRangedPresentation::shootingGroup(callback, stack, animation, requested);
	if(stormGroup != requested)
		return stormGroup;
	if(focusConverted && animation.framesInGroup(requested) == 0)
	{
		const auto attack = requested == ECreatureAnimType::SHOOT_UP ? ECreatureAnimType::ATTACK_UP
			: requested == ECreatureAnimType::SHOOT_DOWN ? ECreatureAnimType::ATTACK_DOWN : ECreatureAnimType::ATTACK_FRONT;
		return animation.framesInGroup(attack) != 0 ? attack : ECreatureAnimType::ATTACK_FRONT;
	}
	const auto group = thunarRangedPresentation::shootingGroup(stack, animation, requested);
	// A shooter without native shooting frames (Priestess, Archpriestess) casts its
	// shot with the flourish pose, in which the rider raises her sword.
	if(animation.framesInGroup(group) == 0 && animation.framesInGroup(ECreatureAnimType::MOUSEON) > 0)
		return ECreatureAnimType::MOUSEON;
	return group;
}
}

RangedAttackAnimation::RangedAttackAnimation(BattleInterface & owner_, const CStack * attacker, BattleHex dest_, const CStack * defender)
	: AttackAnimation(owner_, attacker, dest_, defender),
	  projectileEmitted(false)
{
	setSound(getCreature()->sounds.shoot);
}

bool RangedAttackAnimation::init()
{
	setAnimationGroup();
	initializeProjectile();

	return AttackAnimation::init();
}

void RangedAttackAnimation::setAnimationGroup()
{
	Point shooterPos = stackAnimation(attackingStack)->pos.topLeft();
	Point shotTarget = owner.stacksController->getStackPositionAtHex(dest, defendingStack);

	//maximal angle in radians between straight horizontal line and shooting line for which shot is considered to be straight (absolute value)
	static const double straightAngle = 0.2;

	double projectileAngle = -atan2(shotTarget.y - shooterPos.y, std::abs(shotTarget.x - shooterPos.x));

	// Calculate projectile start position. Offsets are read out of the CRANIM.TXT.
	if (projectileAngle > straightAngle)
		setGroup(getUpwardsGroup());
	else if (projectileAngle < -straightAngle)
		setGroup(getDownwardsGroup());
	else
		setGroup(getForwardGroup());
}

void RangedAttackAnimation::initializeProjectile()
{
	const CCreature *shooterInfo = getCreature();
	Point shotTarget = owner.stacksController->getStackPositionAtHex(dest, defendingStack) + Point(225, 225);
	Point shotOrigin = stackAnimation(attackingStack)->pos.topLeft() + Point(222, 265);
	int multiplier = stackFacingRight(attackingStack) ? 1 : -1;

	if (getGroup() == getUpwardsGroup())
	{
		shotOrigin.x += ( -25 + shooterInfo->animation.upperRightMissileOffsetX ) * multiplier;
		shotOrigin.y += shooterInfo->animation.upperRightMissileOffsetY;
	}
	else if (getGroup() == getDownwardsGroup())
	{
		shotOrigin.x += ( -25 + shooterInfo->animation.lowerRightMissileOffsetX ) * multiplier;
		shotOrigin.y += shooterInfo->animation.lowerRightMissileOffsetY;
	}
	else if (getGroup() == getForwardGroup())
	{
		shotOrigin.x += ( -25 + shooterInfo->animation.rightMissileOffsetX ) * multiplier;
		shotOrigin.y += shooterInfo->animation.rightMissileOffsetY;
	}
	else
	{
		assert(0);
	}

	createProjectile(shotOrigin, shotTarget);
}

void RangedAttackAnimation::emitProjectile()
{
	logAnim->debug("Ranged attack projectile emitted");
	owner.projectilesController->emitStackProjectile(attackingStack);
	projectileEmitted = true;
}

void RangedAttackAnimation::tick(uint32_t msPassed)
{
	// animation should be paused if there is an active projectile
	if (projectileEmitted)
	{
		if (!owner.projectilesController->hasActiveProjectile(attackingStack, false))
		{
			if(!projectileImpactEmitted)
			{
				projectileImpactEmitted = true;
				playProjectileImpact();
			}
			owner.executeAnimationStage(EAnimationEvents::HIT);
		}
	}

	bool stackHasProjectile = owner.projectilesController->hasActiveProjectile(stack, true);

	if (!projectileEmitted || stackHasProjectile)
		stackAnimation(attackingStack)->playUntil(getAttackClimaxFrame());
	else
		stackAnimation(attackingStack)->playUntil(static_cast<size_t>(-1));

	AttackAnimation::tick(msPassed);

	if (!projectileEmitted)
	{
		// emit projectile once animation playback reached "climax" frame
		if ( stackAnimation(attackingStack)->getCurrentFrame() >= getAttackClimaxFrame() )
		{
			emitProjectile();
			return;
		}
	}
}

RangedAttackAnimation::~RangedAttackAnimation()
{
	if(presentationAborted)
		return; // This presentation allocated no projectile and must not fake an emission.

	assert(!owner.projectilesController->hasActiveProjectile(attackingStack, false));
	assert(projectileEmitted);

	// FIXME: is this possible? Animation is over but we're yet to fire projectile?
	if (!projectileEmitted)
	{
		logAnim->warn("Shooting animation has finished but projectile was not emitted! Emitting it now...");
		emitProjectile();
	}
}

ShootingAnimation::ShootingAnimation(BattleInterface & owner, const CStack * attacker, BattleHex _dest, const CStack * _attacked,
	bool focusRanged, bool focusConverted, bool broodReach, bool gaze)
	: RangedAttackAnimation(owner, attacker, _dest, _attacked),
	  focusMagicRanged(focusRanged), focusMagicConverted(focusConverted), mutatedBroodReach(broodReach), obeliskGaze(gaze)
{
	logAnim->debug("Created ShootingAnimation for %s", stack->getName());
	if(obeliskGaze)
		setSound(getCreature()->sounds.attack);
	else if(stormHeraldRangedPresentation::convertedAir(*owner.getBattle(), *attacker))
		setSound(CreatureID(CreatureID::decode("core:stormElemental")).toCreature()->sounds.shoot);
	else if(focusMagicRanged && !stormHeraldRangedPresentation::nativeShot(*owner.getBattle(), *attacker))
		setSound(AudioPath::builtin("ZELTSHOT.wav"));
}

bool ShootingAnimation::init()
{
	if(focusMagicConverted
		|| newHorizonsCreatureSpecialtyCapabilities::stonecallerRanged(*attackingStack)
		|| stormHeraldRangedPresentation::convertedAir(*owner.getBattle(), *attackingStack))
	{
		setAnimationGroup();
		if(stackAnimation(attackingStack)->framesInGroup(getGroup()) == 0)
		{
			logGlobal->error("Temporary ranged presentation has neither a native shooting group nor an attack pose");
			presentationAborted = true;
			BattleInterface & completionOwner = owner;
			delete this;
			completionOwner.executeAnimationStage(EAnimationEvents::HIT);
			return false;
		}
	}
	return RangedAttackAnimation::init();
}

void ShootingAnimation::initializeProjectile()
{
	if(obeliskGaze)
	{
		const auto target = owner.stacksController->getStackPositionAtHex(dest, defendingStack) + Point(225, 225);
		const int face = stackFacingRight(attackingStack) ? 1 : -1;
		createProjectile(stackAnimation(attackingStack)->pos.topLeft() + Point(222 + 18 * face, 215), target);
		return;
	}
	if(stormHeraldRangedPresentation::convertedAir(*owner.getBattle(), *attackingStack))
	{
		const auto target = owner.stacksController->getStackPositionAtHex(dest, defendingStack) + Point(225, 225);
		createProjectile(stackAnimation(attackingStack)->pos.topLeft() + Point(225, 225), target);
		return;
	}
	if(focusMagicConverted)
	{
		const auto target = owner.stacksController->getStackPositionAtHex(dest, defendingStack) + Point(225, 225);
		createProjectile(stackAnimation(attackingStack)->pos.topLeft() + Point(222, 225), target);
		return;
	}
	if(const auto origin = thunarRangedPresentation::originForShot(*attackingStack,
		*stackAnimation(attackingStack), getGroup(), stackFacingRight(attackingStack)))
	{
		const auto target = owner.stacksController->getStackPositionAtHex(dest, defendingStack) + Point(225, 225);
		createProjectile(stackAnimation(attackingStack)->pos.topLeft() + *origin, target);
		return;
	}
	RangedAttackAnimation::initializeProjectile();
}

void ShootingAnimation::createProjectile(const Point & from, const Point & dest) const
{
	const bool nativeStormShot = stormHeraldRangedPresentation::nativeShot(*owner.getBattle(), *attackingStack);
	owner.projectilesController->createProjectile(attackingStack, from, dest, focusMagicRanged && !nativeStormShot, mutatedBroodReach, obeliskGaze);
}

void ShootingAnimation::playProjectileImpact()
{
	if(obeliskGaze || (focusMagicRanged && !stormHeraldRangedPresentation::nativeShot(*owner.getBattle(), *attackingStack)))
		return;
	const auto & impact = getCreature()->animation.projectileImpactName;
	if(!impact.empty() && dest.isValid())
		owner.stacksController->addNewAnim(new EffectAnimation(owner, impact, dest));
}

uint32_t ShootingAnimation::getAttackClimaxFrame() const
{
	if(const auto frame = stormHeraldRangedPresentation::climaxForShot(*owner.getBattle(), *attackingStack,
		*stackAnimation(attackingStack), getGroup()))
		return static_cast<uint32_t>(*frame);
	if(const auto frame = thunarRangedPresentation::climaxForShot(*attackingStack,
		*stackAnimation(attackingStack), getGroup()))
		return static_cast<uint32_t>(*frame);
	const CCreature *shooterInfo = getCreature();

	uint32_t maxFrames = stackAnimation(attackingStack)->framesInGroup(getGroup());
	uint32_t climaxFrame = shooterInfo->animation.attackClimaxFrame;
	uint32_t selectedFrame = std::clamp<int>(shooterInfo->animation.attackClimaxFrame, 1, maxFrames);

	if (climaxFrame != selectedFrame)
		logGlobal->warn("Shooter %s has ranged attack climax frame set to %d, but only %d available!", shooterInfo->getNamePluralTranslated(), climaxFrame, maxFrames);

	return selectedFrame - 1; // H3 counts frames from 1
}

ECreatureAnimType ShootingAnimation::getUpwardsGroup() const
{
	return shootingGroup(*owner.getBattle(), *attackingStack,
		*stackAnimation(attackingStack), ECreatureAnimType::SHOOT_UP, focusMagicConverted, obeliskGaze);
}

ECreatureAnimType ShootingAnimation::getForwardGroup() const
{
	return shootingGroup(*owner.getBattle(), *attackingStack,
		*stackAnimation(attackingStack), ECreatureAnimType::SHOOT_FRONT, focusMagicConverted, obeliskGaze);
}

ECreatureAnimType ShootingAnimation::getDownwardsGroup() const
{
	return shootingGroup(*owner.getBattle(), *attackingStack,
		*stackAnimation(attackingStack), ECreatureAnimType::SHOOT_DOWN, focusMagicConverted, obeliskGaze);
}
