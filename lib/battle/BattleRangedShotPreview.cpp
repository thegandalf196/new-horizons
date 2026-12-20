/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "BattleRangedShotPreview.h"
#include "CUnitState.h"
#include "NewHorizonsCombatSkills.h"
#include "../combatScripts/IDamageCalculatorScript.h"
#include "../combatScripts/NativeDamageFacts.h"
#include "../combatScripts/NativeDamageFactors.h"

battle::RangedShotPreview CBattleInfoCallback::battleRangedShotPreview(const battle::Unit & shooter,
	const BattleHex & origin, const BattleHex & target) const
{
	using battle::RangedShotPreview;
	RETURN_IF_NOT_BATTLE(RangedShotPreview::IMPOSSIBLE);
	if(!origin.isAvailable() || !target.isAvailable())
		return RangedShotPreview::IMPOSSIBLE;

	// A detached copy stands at the origin; the live unit and the battle stay as they are.
	const auto state = shooter.acquireState();
	state->setPosition(origin);
	if(state->coversPos(target))
		return RangedShotPreview::IMPOSSIBLE;

	const battle::Unit * occupant = battleGetUnitByPos(target, true);
	if(occupant && occupant->unitId() == shooter.unitId())
		occupant = nullptr; // a hex the shooter leaves is empty in the previewed state

	if(occupant)
	{
		if(!battleCanShootAction(state.get(), target))
			return RangedShotPreview::IMPOSSIBLE;
		return battleRangedShotPenalised(*state, occupant, occupant->getPosition())
			? RangedShotPreview::REDUCED : RangedShotPreview::FULL;
	}

	// The hypothetical target is hostile to the shooter, so standing adjacent it engages
	// the shooter just as an enemy there would: the same gate battleCanShoot applies.
	const bool adjacent = state->getSurroundingHexes().contains(target);
	const bool shooterFree = battleCanShoot(state.get()) && (state->canShootBlocked() || !adjacent);
	const BattleHexArray targetHexes{target};
	if(battleCounterBatteryControlsMachineTargetsOnly(state.get())
		|| !battleShotReaches(state.get(), targetHexes, true, adjacent, shooterFree))
		return RangedShotPreview::IMPOSSIBLE;
	return battleRangedShotPenalised(*state, nullptr, target) ? RangedShotPreview::REDUCED : RangedShotPreview::FULL;
}

bool CBattleInfoCallback::battleRangedShotPenalised(const battle::Unit & shooter, const battle::Unit * target,
	const BattleHex & targetHex) const
{
	// The payload the damage calculation would prepare for this shot, limited to the
	// facts that decide its range penalties.
	DamageAttackInfo payload;
	payload.attacker = &shooter;
	payload.defender = target;
	payload.attackerHex = shooter.getPosition();
	payload.defenderHex = targetHex;
	payload.shooting = true;
	// Every shot is physical or a Magic Shot (BattleAttackInfo), so the flags always apply.
	payload.physicalDamage = newHorizonsCombatSkills::isPhysicalAttackDamage(&shooter, true);
	payload.targetedRangedCommand = battleIsTargetedRangedCommand(&shooter, target, true, false);
	const BattleHexArray hypotheticalTarget{targetHex};
	const auto & targetHexes = target ? target->getHexes(targetHex) : hypotheticalTarget;
	prepareRangedPenaltyFlags(shooter, battleGetOwnerHero(&shooter), targetHexes, payload);
	nativeDamage::Facts facts;
	nativeDamage::captureRangePenalties(*this, payload, facts);
	return nativeDamage::rangedPenaltyApplies(payload, facts);
}
