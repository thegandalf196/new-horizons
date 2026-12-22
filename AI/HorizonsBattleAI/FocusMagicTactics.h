/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "HeroActions.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsCreatureAbilitySuppression.h"
#include "../../lib/battle/NewHorizonsFocusMagic.h"
#include "../../lib/battle/NewHorizonsForestAmbush.h"
#include "../../lib/battle/NewHorizonsRangefinder.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/NewHorizonsSorceryRevision.h"

namespace horizonsCombat
{
inline double focusMagicValue(const CPlayerBattleCallback & battle, const CGHeroInstance & hero,
	const CStack & actor, const CStack & recipient, SpellID spell)
{
	if(!recipient.getPosition().isAvailable() || newHorizonsFocusMagic::active(recipient)
		|| recipient.isNewHorizonsFrozen() || recipient.hasBonusOfType(BonusType::NOT_ACTIVE)
		|| recipient.hasBonusOfType(BonusType::CANNOT_SHOOT) || recipient.valOfBonuses(BonusType::FORGETFULL) >= 100
		|| newHorizonsCreatureAbilitySuppression::suppressionLevel(recipient) > 0
		|| (!recipient.canShootBlocked() && battle.battleIsUnitBlocked(&recipient)))
		return 0;

	const bool nativeShooter = recipient.isShooter();
	const int effectLevel = hero.getSpellSchoolLevel(spell.toSpell());
	const int ammo = newHorizonsFocusMagic::ammoForRank(effectLevel);
	const int attackBonus = newHorizonsSorceryRevision::focusRangedAttack(&hero, spell, effectLevel);
	const double boostFactor = 1.0 + attackBonus * 0.05;
	const auto rangeLimit = newHorizonsRangefinder::legalRangeBonus(recipient);
	const int effectiveRange = nativeShooter ? (rangeLimit ? rangeLimit->val : recipient.getShootingRangeDistance())
		: newHorizonsFocusMagic::DEFAULT_RANGE;
	const auto reach = battle.getReachability(&recipient);
	const auto landings = battle.battleGetAvailableHexes(reach, &recipient, false);
	double existingAttack = 0;
	double focusedShot = 0;
	double remainingEnemyValue = 0;
	bool threatened = false;
	for(const auto * enemy : battle.battleAliveUnits())
	{
		if(!battle.battleMatchActionController(&recipient, enemy) || !enemy->getPosition().isAvailable() || enemy->isInvincible())
			continue;
		const auto damageValue = [&](const BattleAttackInfo & attack, double factor)
		{
			const auto estimate = battle.battleEstimateDamage(attack);
			const double average = (double(estimate.damage.min) + estimate.damage.max) * 0.5;
			return healthValue(*enemy, std::min<double>(enemy->getAvailableHealth(), average * factor));
		};
		BattleHex landing;
		const auto steps = reach.distToNearestNeighbour(&recipient, enemy, &landing);
		if(landing.isAvailable() && landings.contains(landing) && battle.battleCanAttackUnitAction(&recipient, enemy)
			&& battle.isMeleeAttackPossibleWithLongReach(&recipient, enemy, landing))
		{
			BattleAttackInfo melee(&recipient, enemy, steps, false);
			melee.attackerPos = landing;
			existingAttack = std::max(existingAttack, damageValue(melee, 1));
		}
		if(newHorizonsForestAmbush::protectsFromRangedOrSpell(enemy)
			|| (effectiveRange > 0 && !battle.isEnemyUnitWithinSpecifiedRange(recipient.getPosition(), enemy, effectiveRange))
			|| (nativeShooter && !battle.battleCanShootAction(&recipient, enemy->getPosition())))
			continue;
		const BattleAttackInfo shot(&recipient, enemy, 0, true);
		if(nativeShooter)
			existingAttack = std::max(existingAttack, damageValue(shot, 1));
		focusedShot = std::max(focusedShot, damageValue(shot, boostFactor));
		remainingEnemyValue += healthValue(*enemy, enemy->getAvailableHealth());
		threatened |= BattleHex::getDistance(recipient.getPosition(), enemy->getPosition()) <= enemy->getMovementRange(0) + 1;
	}
	// Only the current shot is certain. Discount later shots if an enemy can close before another volley.
	const double opportunities = 1 + std::max(0, ammo - 1) * (threatened ? 0.15 : 0.55);
	const double gain = std::max(0.0, focusedShot - existingAttack);
	return std::min(remainingEnemyValue, gain * opportunities)
		* (&recipient == &actor ? 1.0 : recipient.willMove() ? 0.85 : 0.45);
}
}
