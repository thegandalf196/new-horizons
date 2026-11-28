/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StormHeraldProjection.h"
#include "AttackPossibility.h"
#include "AttackPreviewHitContext.h"
#include "HypotheticBattle.h"
#include "PhysicalStrikeProjection.h"
#include "SearchBudget.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/NewHorizonsArmorer.h"
#include "../../lib/battle/NewHorizonsConfluxCombatSpecialties.h"
namespace stormHeraldAI
{
Plan prepare(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	Plan result;
	if(!attack.attacker || !attack.defender || !attack.shooting || attack.retaliation
		|| attack.secondaryAttack || attack.bracePreemptive || attack.preemptiveDamagePercent > 0
		|| attack.cleaveDamagePercent > 0) return result;
	const int jumps = newHorizonsConfluxCombat::stormHeraldJumps(battle, *attack.attacker);
	if(jumps <= 0) return result;
	const auto range = battle.battleAttackBaseDamageRange(attack);
	result.active = true;
	result.sampledBase = range.min + (range.max - range.min) / 2;
	auto bound = attack;
	bound.sampledBaseDamage = result.sampledBase;
	result.primaryDamage = battle.battleExpectedLuckDamage(bound);
	const auto targets = newHorizonsConfluxCombat::stormHeraldTargets(battle, *attack.attacker, *attack.defender, jumps);
	for(const auto * target : targets)
	{
		bound.defender = target;
		bound.defenderPos = target->getPosition();
		result.jumps.push_back({target->unitId(), battle.battleExpectedLuckDamage(bound)});
	}
	return result;
}
float value(const Plan & plan, const BattleAttackInfo & original,
	const std::shared_ptr<HypotheticBattle> & branch, DamageCache & cache)
{
	float result = 0;
	for(const auto & hit : plan.jumps)
	{
		const auto * target = branch->battleGetUnitByID(hit.target);
		const auto provenance = battleAIDamageProvenance(original.attacker, original.physicalDamage);
		const auto damage = battleAIProjectDamage(target, hit.damage, provenance);
		result += AttackPossibility::calculateDamageReduce(original.attacker, target, damage.healthLoss, cache, branch);
	}
	return result;
}
Outcome apply(const Plan & plan, const BattleAttackInfo & original,
	const std::shared_ptr<HypotheticBattle> & owner, DamageCache & cache, PhysicalStrikeProjection & tactics)
{
	Outcome result;
	auto & branch = *owner;
	for(const auto & hit : plan.jumps)
	{
		battleSearch::require(branch.searchBudget().get(), battleSearch::WorkKind::Node);
		auto target = branch.getForUpdate(hit.target);
		auto attack = original;
		attack.attacker = branch.battleGetUnitByID(original.attacker->unitId());
		attack.defender = target.get();
		attack.defenderPos = target->getPosition();
		attack.sampledBaseDamage = plan.sampledBase;
		const auto lastStand = AttackPreviewHitContext::resolveUnspentLastStand(branch, attack, target.get(), hit.damage);
		auto damage = lastStand.first.damageToApply;
		const auto provenance = battleAIDamageProvenance(attack.attacker, attack.physicalDamage);
		const auto projected = battleAIProjectDamage(target.get(), damage, provenance);
		result.damageReduce += AttackPossibility::calculateDamageReduce(attack.attacker, target.get(),
			projected.healthLoss, cache, owner);
		const bool wasAlive = target->alive();
		tactics.damage(branch, attack, *target, damage, provenance);
		if(wasAlive && !target->alive()) branch.releaseSerpentBindingsForDeath(*target);
		AttackPreviewHitContext::applyUnspentLastStand(branch, target.get(), lastStand.first, lastStand.second,
			false, true);
		result.hits.push_back({std::move(target), hit.damage, projected.appliedDamage});
	}
	return result;
}
}
