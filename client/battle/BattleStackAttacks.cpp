/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleStacksController.h"
#include "BattleAnimationClasses.h"
#include "BattleEffectsController.h"
#include "BattleInterface.h"
#include "../GameInstance.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsDungeonCreatureSpecialties.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/spells/CSpell.h"

bool BattleStacksController::shouldAttackFacingRight(const CStack * attacker, const CStack * defender)
{
	bool mustReverse = owner.getBattle()->isToReverse(attacker, defender);

	if (attacker->unitSide() == BattleSide::ATTACKER)
		return !mustReverse;
	else
		return mustReverse;
}

void BattleStacksController::stackAttacking( const StackAttackInfo & info )
{
	owner.checkForAnimations();
	if(stageRangedChainHop(info))
		return;
	stageAerialExcursion(info);

	auto attacker    = info.attacker;
	auto defender    = info.defender;
	auto tile        = info.tile;
	auto spellEffect = info.spellEffect;
	bool needsReverse = false;

	const bool longWeaponMelee = (attacker->hasBonusOfType(BonusType::LONG_WEAPON)
		|| attacker->hasBonusOfType(BonusType::LONG_REACH))
		&& !owner.getBattle()->isMeleeAttackPossible(attacker, defender);

	if (info.indirectAttack || longWeaponMelee)
	{
		needsReverse = shouldRotate(attacker, attacker->getPosition(), info.tile);
	}
	else
	{
		needsReverse = shouldAttackFacingRight(attacker, defender) != facingRight(attacker);
	}

	if (needsReverse && !info.aerialExcursion)
	{
		owner.addToAnimationStage(EAnimationEvents::MOVEMENT, [this, attacker]()
		{
			addNewAnim(new ReverseAnimation(owner, attacker, attacker->getPosition()));
		});
	}

	if(info.lucky)
	{
		owner.addToAnimationStage(EAnimationEvents::BEFORE_HIT, [this, attacker, info]() {
			owner.appendBattleLog(info.attacker->formatGeneralMessage(-45, &GAME->translator()));
			owner.effectsController->displayEffect(EBattleEffect::GOOD_LUCK, AudioPath::builtin("GOODLUCK"), attacker->getPosition());
		});
	}

	if(info.unlucky)
	{
		owner.addToAnimationStage(EAnimationEvents::BEFORE_HIT, [this, attacker, info]() {
			owner.appendBattleLog(info.attacker->formatGeneralMessage(-44, &GAME->translator()));
			owner.effectsController->displayEffect(EBattleEffect::BAD_LUCK, AudioPath::builtin("BADLUCK"), attacker->getPosition());
		});
	}

	if(info.deathBlow)
	{
		if (defender)
		{
			owner.addToAnimationStage(EAnimationEvents::BEFORE_HIT, [this, defender, info]() {
				owner.appendBattleLog(info.attacker->formatGeneralMessage(365, &GAME->translator()));
				owner.effectsController->displayEffect(EBattleEffect::DEATH_BLOW, AudioPath::builtin("DEATHBLO"), defender->getPosition());
			});
		}

		for(auto elem : info.secondaryDefender)
		{
			owner.addToAnimationStage(EAnimationEvents::BEFORE_HIT, [this, elem]() {
				owner.effectsController->displayEffect(EBattleEffect::DEATH_BLOW, elem->getPosition());
			});
		}
	}

	const bool mutatedBroodReach = longWeaponMelee
		&& newHorizonsDungeonCreatures::mutatedBrood(*owner.getBattle(), *attacker);
	const bool obeliskGaze = info.indirectAttack
		&& newHorizonsCartEffects::obeliskRangedGaze(*owner.getBattle(), attacker);
	owner.addToAnimationStage(EAnimationEvents::ATTACK, [this, attacker, tile, defender, info, mutatedBroodReach, obeliskGaze]()
	{
		if (info.indirectAttack || mutatedBroodReach)
		{
			addNewAnim(new ShootingAnimation(owner, attacker, tile, defender, info.focusMagicRanged,
				info.focusMagicConverted, mutatedBroodReach, obeliskGaze));
		}
		else
		{
			addNewAnim(new MeleeAttackAnimation(owner, attacker, tile, defender, info.playCustomAnimation,
				info.aerialExcursion ? info.aerialExcursion->landing : BattleHex::INVALID));
		}
	});

	if (info.spellEffect != SpellID::NONE)
	{
		owner.addToAnimationStage(EAnimationEvents::HIT, [this, spellEffect, tile]()
		{
			owner.displaySpellHit(spellEffect.toSpell(), tile);
		});
	}

	//return, animation playback will be handled by stacksAreAttacked
}
