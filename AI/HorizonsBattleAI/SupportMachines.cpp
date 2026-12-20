#include "StdInc.h"
#include "SupportMachines.h"
#include "HeroActions.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/FirstAidTargeting.h"
#include "../../lib/battle/NewHorizonsBulwark.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/tentActions/TentMultiTargetPlan.h"
#include <numeric>

namespace
{
double bestShot(const CPlayerBattleCallback & battle, const battle::Unit & shooter, const battle::Units & living)
{
	double best = 0;
	for(const auto * enemy : living)
	{
		if(!battle.battleMatchActionController(&shooter, enemy))
			continue;
		for(const auto hex : enemy->getHexes())
		{
			if(!battle.battleCanShootAction(&shooter, hex))
				continue;
			BattleAttackInfo shot(&shooter, enemy, 0, true);
			shot.attackerPos = shooter.getPosition();
			shot.defenderPos = hex;
			const auto damage = battle.battleEstimateDamage(shot).damage;
			best = std::max(best, horizonsCombat::healthValue(*enemy,
				std::min(enemy->getAvailableHealth(), std::midpoint(damage.min, damage.max))));
		}
	}
	return best;
}
}

BattleAction horizonsCombat::tentAction(const CPlayerBattleCallback & battle, const CStack & healer)
{
	auto best = newHorizonsEquipment::chooseTentTreatment(battle, &healer).value_or(BattleAction::makeDefend(&healer));
	const auto context = tentActions::context(battle, &healer);
	if(!context || context->kind != tentActions::Kind::SHADOW_APOTHECARY)
		return best;

	double bestValue = 0;
	if(best.actionType == EActionType::STACK_HEAL)
	{
		const auto target = best.getTarget(&battle);
		const auto plan = tentActions::planMultiTarget(*context, target);
		bestValue = healthValue(*target.front().unitValue, plan.totalHealedHP());
	}
	const auto living = battle.battleAliveUnits();
	for(const auto * patient : living)
	{
		if(!patient->canMove() || !patient->canShoot() || !battle.battleMatchActionController(&healer, patient, true)
			|| !battle.battleIsUnitBlocked(patient))
			continue;
		const auto currentShot = bestShot(battle, *patient, living);
		auto moved = patient->acquireState();
		for(const auto hex : tentActions::validApothecaryDestinations(*context, *patient))
		{
			moved->setPosition(hex);
			const auto gain = bestShot(battle, *moved, living) - currentShot;
			if(gain <= 0)
				continue;
			const auto plan = tentActions::planMultiTarget(*context, {battle::Destination(patient), battle::Destination(hex)});
			if(!plan.legal())
				continue;
			// Treatment is immediate. The shot is an opportunity until the patient activates.
			const double value = healthValue(*patient, plan.totalHealedHP()) + gain * (patient->willMove() ? 0.5 : 0.25);
			if(value > bestValue)
			{
				bestValue = value;
				best = BattleAction::makeHeal(&healer, patient);
				best.aimToHex(hex);
			}
		}
	}
	return best;
}

double horizonsCombat::venomShotValue(const CPlayerBattleCallback & battle, const BattleAttackInfo & shot, int64_t expectedDamage)
{
	if(expectedDamage <= 0 || expectedDamage >= shot.defender->getAvailableHealth() || !newHorizonsCartEffects::venomShooter(*shot.attacker))
		return 0;
	const auto * state = dynamic_cast<const battle::CUnitState *>(shot.defender);
	const auto shield = state ? state->getHealth().getTemporaryHitPoints() : 0;
	const auto hit = newHorizonsCartEffects::primaryHit(battle, shot, expectedDamage, shield);
	if(hit.poison <= 0)
		return 0;
	auto after = shot.defender->acquireState();
	const auto existingTick = newHorizonsBulwark::physicalPoisonTickDamage(after.get());
	if(!newHorizonsCartEffects::applyPoison(*after, hit, battle.battleGetOwner(shot.attacker)))
		return 0;
	// Credit only the improvement on the first pending tick. Another shot or cleanse
	// before the second activation can remove all remaining value.
	const auto extra = std::max<int64_t>(0, hit.poison - existingTick);
	return healthValue(*shot.defender, std::min(extra, shot.defender->getAvailableHealth() - expectedDamage));
}
