/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "FirstAidTargeting.h"
#include "CBattleInfoCallback.h"
#include "HealingPreview.h"
#include "CUnitState.h"
#include "tentActions/TentActionPlan.h"
#include "tentActions/TentMultiTargetChooser.h"
#include <limits>
#include <tuple>

namespace newHorizonsEquipment
{
namespace
{
/// A cleanse that lets a disabled patient act again outranks everything else.
bool savesActivation(const battle::Unit & patient, const tentActions::Plan & plan)
{
	if(patient.canMove() || plan.cleansedBonuses.empty())
		return false;
	bool saved = false;
	battle::withBonusesRemoved(patient, plan.cleansedBonuses, [&](battle::CUnitState & afterTreatment)
	{
		saved = afterTreatment.canMove();
	});
	return saved;
}

/// HP-equivalent value of the parts that restore no HP: a removed harmful effect,
/// returned Mana, the expected Mire Coven Lodge buff and the tonic's reachable restoration.
int64_t supportValue(const tentActions::Plan & plan)
{
	int64_t value = plan.tonicValue + plan.mana * 10;
	if(!plan.cleansedBonuses.empty())
		value += 50;
	if(!plan.buffs.empty())
		value += 30;
	return value;
}

/// A Tent outside the shared Quartermaster rules keeps its plain treatment.
std::optional<BattleAction> choosePlainTreatment(const CBattleInfoCallback & battle, const battle::Unit * healer)
{
	std::optional<std::pair<int64_t, uint32_t>> best;
	std::optional<BattleAction> action;
	for(const auto * patient : battle.battleGetAllUnits(false))
	{
		if(!battle.battleCanHealWithFirstAidTent(healer, patient))
			continue;
		const auto healed = battle.battleGetFirstAidHealingPreview(healer, patient).totalHealedHP();
		if(healed <= 0)
			continue;
		const std::pair<int64_t, uint32_t> rank{healed, std::numeric_limits<uint32_t>::max() - patient->unitId()};
		if(!best || rank > *best)
		{
			best = rank;
			action = BattleAction::makeHeal(healer, patient);
		}
	}
	return action;
}
}

std::optional<BattleAction> chooseTentTreatment(const CBattleInfoCallback & battle,
	const battle::Unit * healer)
{
	if(!healer || !healer->isFirstAidTent() || !healer->alive())
		return std::nullopt;
	const auto context = tentActions::context(battle, healer);
	if(!context)
		return choosePlainTreatment(battle, healer);
	if(tentActions::isMultiTargetKind(context->kind))
		return tentActions::chooseMultiTargetAction(*context);
	using Rank = std::tuple<bool, int32_t, int64_t>;
	std::optional<Rank> best;
	std::optional<BattleAction> action;
	uint32_t bestId = std::numeric_limits<uint32_t>::max();
	for(const auto * patient : battle.battleGetAllUnits(false))
	{
		const auto plan = tentActions::plan(*context, *patient);
		if(!plan.legal())
			continue;
		const Rank rank{savesActivation(*patient, plan), plan.restoredCount, plan.totalHealedHP() + supportValue(plan)};
		if(std::get<2>(rank) <= 0 && !std::get<0>(rank))
			continue;
		if(!best || rank > *best || (rank == *best && patient->unitId() < bestId))
		{
			best = rank;
			bestId = patient->unitId();
			action = BattleAction::makeHeal(healer, patient);
		}
	}
	return action;
}
}
