/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartReliquary.h"
#include "NewHorizonsCartEffects.h"
#include "IBattleState.h"
#include "CBattleInfoCallback.h"
#include "CUnitState.h"
#include "NewHorizonsCombatSkills.h"
#include "../mapObjects/CGHeroInstance.h"
#include <limits>

namespace newHorizonsCartEffects
{
namespace
{
const battle::Unit * recipient(const CBattleInfoCallback & battle, BattleSide side)
{
	const battle::Unit * best = nullptr;
	int64_t greatest = 0;
	for(const auto * unit : battle.battleAliveUnits())
	{
		if(unit->unitSide() != side || battle.battleGetActionController(unit) != battle.sideToPlayer(side)
			|| !unit->hasBonusOfType(BonusType::UNDEAD)
			|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(unit))
			continue;
		const auto probe = unit->acquireState();
		int64_t maximum = std::numeric_limits<int64_t>::max();
		const auto capacity = probe->restoreCasualties(maximum, EHealPower::ONE_BATTLE).healedHealthPoints;
		if(capacity > greatest || (capacity > 0 && capacity == greatest && best && unit->unitId() < best->unitId()))
		{
			best = unit;
			greatest = capacity;
		}
	}
	return best;
}
}
void resolveDestroyed(IBattleState & state, const CBattleInfoCallback & battle,
	const std::set<uint32_t> & candidates)
{
	for(const auto id : candidates)
	{
		const auto * victim = battle.battleGetUnitByID(id);
		if(!victim || victim->alive() || victim->isSummoned() || victim->isClone()
			|| victim->getPhantomInitialIntegrity() > 0
			|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(victim)
			|| victim->getBattleStartMaximumAggregateHP() <= 0)
			continue;
		const auto beneficiary = victim->unitSide() == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
		const auto * hero = state.getSideHero(beneficiary);
		if(!equipped(hero, FactionID::NECROPOLIS)
			|| battle.battleGetOwner(victim) == state.getSidePlayer(beneficiary))
			continue;
		auto receipt = state.getCartEffectState(beneficiary);
		if(!receipt.harvestedUnits.insert(id).second) continue;
		state.setCartEffectState(beneficiary, receipt); // No eligible recipient still spends this event.
		const auto * target = recipient(battle, beneficiary);
		if(!target) continue;
		int64_t budget = fraction(victim->getBattleStartMaximumAggregateHP(),
			std::min(10000, standing(supplyLine(hero), reliquaryBasisPoints(cartScaling(hero)))));
		auto healed = target->acquireState();
		const auto result = healed->restoreCasualties(budget, EHealPower::ONE_BATTLE);
		if(result.healedHealthPoints > 0)
			state.updateUnit(target->unitId(), healed->save(), result.healedHealthPoints);
	}
}
}
