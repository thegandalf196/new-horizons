/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/battle/StrikeAftermath.h"
#include "BattlePrimaryStrikeAftermath.h"
#include "../../lib/battle/NewHorizonsSpecialtyProcs.h"
#include "../../lib/battle/CUnitState.h"
#include "NewHorizonsParalyzingGaze.h"
#include "../CGameHandler.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include <algorithm>
namespace battlePrimaryStrikeAftermath
{
Prepared prepare(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	const std::vector<BattleStackAttacked> & hits)
{
	Prepared result;
	if(!attack.attacker || !attack.defender)
		return result;
	result.toxicSting = battleToxicSting::prepare(battle, attack, hits);
	BattleAttack equipmentHits;
	equipmentHits.bsa = hits;
	result.equipment = newHorizonsCartEffects::preparePrimary(battle, attack, equipmentHits);
	result.source = attack.attacker->unitId();
	result.target = attack.defender->unitId();
	result.hostilePrimaryMelee = attack.physicalDamage && !attack.shooting && !attack.retaliation
		&& !attack.secondaryAttack
		&& battle.battleGetOwner(attack.attacker) != battle.battleGetOwner(attack.defender);
	const auto primary = std::ranges::find(hits, result.target, &BattleStackAttacked::stackAttacked);
	const int64_t damage = primary == hits.end() ? 0 : primary->damageAmount;
	if(primary != hits.end())
	{
		result.attackController = newHorizonsAttackControllers::captureStrike(battle, attack, damage);
		result.specialtySpellStrike = !attack.secondaryAttack && !attack.bracePreemptive
			&& attack.preemptiveDamagePercent == 0 && attack.cleaveDamagePercent == 0;
		result.stunChance = newHorizonsSpecialtyProcs::stunChance(battle, attack);
	}
	result.gaze = newHorizonsParalyzingGaze::qualifiesAttack(battle, attack.attacker, attack.defender,
		attack.shooting, attack.physicalDamage, attack.secondaryAttack) && damage > 0;
	result.binding = newHorizonsSerpentsEmbrace::prepareBinding(battle, attack.attacker, attack.defender,
		attack.shooting, attack.physicalDamage, attack.secondaryAttack, hits);
	strikeAftermath::PrimaryHit primaryHit{.landed = primary != hits.end(), .damage = damage};
	const auto unmasked = std::ranges::find_if(hits, [&result](const BattleStackAttacked & hit)
	{
		return hit.stackAttacked == result.target && !hit.isSecondary();
	});
	if(unmasked != hits.end())
	{
		primaryHit.unmasked = true;
		primaryHit.unmaskedDamage = unmasked->damageAmount;
		primaryHit.gone = unmasked->killed() || unmasked->cloneKilled() || unmasked->willRebirth();
	}
	if(const auto * before = dynamic_cast<const battle::CUnitState *>(attack.defender))
		primaryHit.temporaryBefore = before->getHealth().getTemporaryHitPoints();
	for(const auto & hit : hits)
		if(const auto * struck = battle.battleGetUnitByID(hit.stackAttacked); struck && battle.battleMatchOwner(attack.attacker, struck))
			primaryHit.enemiesKilled += hit.killedAmount;
	result.plans = strikeAftermath::primaryPlans(battle, attack, primaryHit);
	return result;
}
void recordPrimaryMelee(const Prepared & prepared, std::optional<uint32_t> * victim)
{
	if(prepared.hostilePrimaryMelee && victim)
		*victim = prepared.target;
}
void apply(CGameHandler & game, const CBattleInfoCallback & battle, const Prepared & prepared)
{
	newHorizonsCartEffects::applyPrimary(game, battle, prepared.equipment);
	newHorizonsSerpentsEmbrace::applyBinding(game, battle, prepared.binding);
	if(prepared.gaze)
		newHorizonsParalyzingGaze::applyAfterShot(game, battle, prepared.source, prepared.target, true);
	for(const auto & plan : prepared.plans)
		applyOrdinaryEffect(game, battle, plan);
}
void applyOrdinaryEffect(CGameHandler & game, const CBattleInfoCallback & battle,
	const newHorizonsOrdinaryStrike::EffectPlan & effectPlan)
{
	const auto * recipient = battle.battleGetUnitByID(effectPlan.target);
	if(!recipient || (effectPlan.add.empty() && effectPlan.remove.empty()))
		return;
	auto reaching = strikeAftermath::reachingPlan(*recipient, effectPlan);
	SetStackEffect effect;
	effect.battleID = battle.getBattle()->getBattleID();
	if(!reaching.remove.empty())
		effect.toRemove.emplace_back(effectPlan.target, std::move(reaching.remove));
	if(!reaching.add.empty())
		effect.toAdd.emplace_back(effectPlan.target, std::move(reaching.add));
	if(!effect.toRemove.empty() || !effect.toAdd.empty())
		game.sendAndApply(effect);
}

}
