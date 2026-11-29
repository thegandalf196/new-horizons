/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CBattleInfoCallback.h"
#include "BattleAttackInfo.h"
#include "BattleReach.h"
#include "BattleMeleeApproachQueries.h"
#include "CUnitState.h"
#include "NewHorizonsArmorer.h"
#include "NewHorizonsParalyzingGaze.h"
#include "NewHorizonsCoordinatedMarks.h"
#include "NewHorizonsConfluxCombatSpecialties.h"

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

	const bool ignoreInnate = battleCanUseDefiant(bai, newHorizonsArmorer::DefiantDenialCause::INNATE_BLOCK);
	const bool blocked = bai.attacker->hasBonusOfType(BonusType::BLOCKS_RETALIATION)
		&& (!ignoreInnate || battleHasMagicalRetaliationBlock(bai.attacker));
	const bool distantReach = battleReach::maximumMeleeDistance(*bai.attacker) > 1
		&& !isMeleeAttackPossible(bai.attacker, bai.defender, bai.attackerPos, bai.defenderPos);
	if(blocked || bai.attacker->isInvincible() || distantReach
		|| battleMeleeApproach::isLongWeaponAttack(*this, bai.attacker, bai.defender, bai.attackerPos, bai.defenderPos))
		return ret;
	if(bai.defender->mayHaveBonusType(BonusType::NONE)
		&& newHorizonsCoordinatedMarks::deniesRetaliation(*this, bai))
		return ret;

	static const auto firstStrikeSelector = Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeAll)
		.Or(Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeMelee));
	if(battleShroudDeniesRetaliation(bai) && !bai.defender->hasBonus(firstStrikeSelector)
		&& (ignoreInnate || !battleCanUseDefiant(bai, newHorizonsArmorer::DefiantDenialCause::EXPERT_SHROUD)))
		return ret;

	if(newHorizonsParalyzingGaze::canConsume(*bai.defender)
		&& !battleCanUseDefiant(bai, newHorizonsArmorer::DefiantDenialCause::PARALYZING_GAZE))
		return ret;

	//TODO: rewire once more using interval-based fuzzy arithmetic

	const auto & estimateRetaliation = [&](int64_t damage)
	{
		auto retaliationAttack = bai.reverse();
		auto state = retaliationAttack.attacker->acquireState();
		state->damage(damage);
		retaliationAttack.attacker = state.get();
		if (state->alive())
			return calculateDmgRange(retaliationAttack);
		else
			return DamageEstimation();
	};

	DamageEstimation retaliationMin = estimateRetaliation(ret.damage.min);
	DamageEstimation retaliationMax = estimateRetaliation(ret.damage.max);

	retaliationDmg->damage.min = std::min(retaliationMin.damage.min, retaliationMax.damage.min);
	retaliationDmg->damage.max = std::max(retaliationMin.damage.max, retaliationMax.damage.max);

	retaliationDmg->kills.min = std::min(retaliationMin.kills.min, retaliationMax.kills.min);
	retaliationDmg->kills.max = std::max(retaliationMin.kills.max, retaliationMax.kills.max);

	return ret;
}
