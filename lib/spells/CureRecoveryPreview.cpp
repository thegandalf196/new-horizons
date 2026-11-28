/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CureRecoveryPreview.h"
#include "CurePhysicalAffliction.h"
#include "ISpellMechanics.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/HealingPreview.h"
#include "../battle/PhysicalAffliction.h"
#include "../battle/HealingReceipt.h"
#include <algorithm>
#include <limits>

namespace spells::curePhysical
{
namespace
{
std::vector<Bonus> removalForKind(const battle::Unit & unit, const std::string & kind)
{
	std::vector<Bonus> result;
	for(const auto & affliction : physicalAfflictions::enumerate(unit))
		if(affliction.kind == kind)
		{
			const auto group = physicalAfflictions::removalPlan(unit, affliction);
			result.insert(result.end(), group.begin(), group.end());
		}
	return result;
}
}

std::vector<RecoveryOutcome> recoveryPreview(const Mechanics & mechanics, const battle::Unit & unit)
{
	if(!mechanics.isNewHorizonsCure() || !livingTarget(&unit) || !mechanics.ownerMatches(&unit, true)
		|| !mechanics.isReceptive(&unit))
		return {};
	const auto & rules = mechanics.battle()->getBattle()->getMagicRules();
	auto choices = eligibleKinds(rules, &unit);
	if(choices.empty())
	{
		if(unit.healingCapacity(std::numeric_limits<int64_t>::max(),
			battle::livingPermanentHealingLevel(unit), EHealPower::PERMANENT) <= 0)
			return {};
		choices.emplace_back();
	}
	std::vector<RecoveryOutcome> result;
	for(const auto & kind : choices)
	{
		const int64_t amount = mechanics.applySpellBonus(mechanics.getRecipientEffectValue(&unit), &unit);
		const auto receipt = battle::previewHealingAfterRemoval(unit, removalForKind(unit, kind), amount,
			battle::livingPermanentHealingLevel(unit), EHealPower::PERMANENT);
		result.push_back({kind, receipt.healedHealthPoints, receipt.resurrectedCount});
	}
	return result;
}
}
