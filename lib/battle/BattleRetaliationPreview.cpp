/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "BattleAttackInfo.h"
#include "BattleReach.h"
#include "BattleMeleeApproachQueries.h"
#include "CUnitState.h"
#include "NewHorizonsArmorer.h"
#include "NewHorizonsParalyzingGaze.h"
#include "NewHorizonsConfluxCombatSpecialties.h"
#include "StrikeAftermath.h"
#include "engagement/Engagement.h"

DamageEstimation CBattleInfoCallback::battleEstimateDamage(const BattleAttackInfo & bai, DamageEstimation * retaliationDmg) const
{
	RETURN_IF_NOT_BATTLE({});

	DamageEstimation ret;
	if(!newHorizonsConfluxCombat::stormHeraldPreviewDamage(*this, bai, ret))
		ret = calculateDmgRange(bai);

	if(retaliationDmg == nullptr)
		return ret;

	*retaliationDmg = DamageEstimation();

	if(bai.shooting) //FIXME: handle RANGED_RETALIATION
		return ret;

	if (!bai.defender->ableToRetaliate())	//FIXME: handle situation when NO_RETALIATION bonus is removed during attack
		return ret;

	const bool distantReach = battleReach::maximumMeleeDistance(*bai.attacker) > 1
		&& !isMeleeAttackPossible(bai.attacker, bai.defender, bai.attackerPos, bai.defenderPos);
	const bool answerable = !bai.attacker->isInvincible() && !distantReach
		&& !battleMeleeApproach::isLongWeaponAttack(*this, bai.attacker, bai.defender, bai.attackerPos, bai.defenderPos);
	const auto answers = battle::engagement::meleeAnswers(*this, *bai.attacker, *bai.defender, bai, answerable);
	if(!answers.strikesFirst && !answers.retaliates)
		return ret;

	if(newHorizonsParalyzingGaze::canConsume(*bai.defender)
		&& !battleCanUseDefiant(bai, newHorizonsArmorer::DefiantDenialCause::PARALYZING_GAZE))
		return ret;

	//TODO: rewire once more using interval-based fuzzy arithmetic

	const auto & estimateRetaliation = [&](int64_t damage)
	{
		auto retaliationAttack = bai.reverse();
		auto state = retaliationAttack.attacker->acquireState();
		if(!answers.strikesFirst)
		{
			state->damage(damage);
			if(!state->alive())
				return DamageEstimation();
			const auto stripped = strikeAftermath::noQuarterTargets(*this, bai, {{bai.defender->unitId(), damage}},
				[&state](uint32_t) { return state.get(); });
			if(vstd::contains(stripped, bai.defender->unitId())
				&& (answers.retaliationDefiant || !battleCanUseDefiant(bai, newHorizonsArmorer::DefiantDenialCause::NO_QUARTER)))
				return DamageEstimation();
		}
		retaliationAttack.attacker = state.get();
		return calculateDmgRange(retaliationAttack);
	};

	DamageEstimation retaliationMin = answers.strikesFirst ? estimateRetaliation(0) : estimateRetaliation(ret.damage.min);
	DamageEstimation retaliationMax = answers.strikesFirst ? retaliationMin : estimateRetaliation(ret.damage.max);

	retaliationDmg->damage.min = std::min(retaliationMin.damage.min, retaliationMax.damage.min);
	retaliationDmg->damage.max = std::max(retaliationMin.damage.max, retaliationMax.damage.max);

	retaliationDmg->kills.min = std::min(retaliationMin.kills.min, retaliationMax.kills.min);
	retaliationDmg->kills.max = std::max(retaliationMin.kills.max, retaliationMax.kills.max);

	if(answers.fearless && answers.fearlessChance < 100)
		retaliationDmg->damage.min = retaliationDmg->kills.min = 0;

	return ret;
}
