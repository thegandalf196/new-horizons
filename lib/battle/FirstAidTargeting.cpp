/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "FirstAidTargeting.h"
#include "FirstAidTreatment.h"
#include "CBattleInfoCallback.h"
#include "PhysicalAffliction.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../bonuses/BonusList.h"
#include <limits>
#include <tuple>

namespace newHorizonsEquipment
{
namespace
{
bool savesActivation(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit * patient, const FirstAidHealingPreview & preview)
{
	if(patient->canMove())
		return false;
	auto removed = tentIntrinsicCleanse(battle, healer, patient).removed;
	const auto * hero = battle.battleGetOwnerHero(healer);
	if(preview.survivorHealedHP > 0 && hero
		&& hero->hasActivePerk("new-horizons:warMachines", "new-horizons:warMachines.surgeon"))
	{
		const auto affliction = physicalAfflictions::first(*patient);
		if(affliction)
		{
			const auto physical = physicalAfflictions::removalPlan(*patient, *affliction);
			removed.insert(removed.end(), physical.begin(), physical.end());
		}
	}
	const auto blockers = patient->getUnstackedBonuses(Selector::type()(BonusType::NOT_ACTIVE));
	return !blockers->empty() && std::ranges::all_of(*blockers, [&](const auto & blocker)
	{
		return std::ranges::any_of(removed, [&](const Bonus & entry)
		{
			return entry.type == blocker->type && entry.source == blocker->source
				&& entry.sid == blocker->sid && entry.subtype == blocker->subtype;
		});
	});
}
}

std::optional<BattleAction> chooseTentTreatment(const CBattleInfoCallback & battle,
	const battle::Unit * healer)
{
	if(!healer || !healer->isFirstAidTent())
		return std::nullopt;
	using Rank = std::tuple<bool, int32_t, int64_t, bool>;
	std::optional<Rank> best;
	std::optional<BattleAction> action;
	uint32_t bestId = std::numeric_limits<uint32_t>::max();
	for(const auto * patient : battle.battleGetAllUnits(false))
	{
		if(!battle.battleCanHealWithFirstAidTent(healer, patient))
			continue;
		const auto preview = battle.battleGetFirstAidHealingPreview(healer, patient);
		if(preview.totalHealedHP() <= 0 && !preview.intrinsicCleanse && !preview.usefulRider)
			continue;
		const Rank rank{savesActivation(battle, healer, patient, preview),
			preview.restoredCount, preview.totalHealedHP(), preview.usefulRider};
		if(!best || rank > *best || (rank == *best && patient->unitId() < bestId))
		{
			best = rank;
			bestId = patient->unitId();
			action = BattleAction::makeHeal(healer, patient);
		}
	}
	for(int i = 0; i < static_cast<int>(EWallPart::PARTS_COUNT); ++i)
	{
		const auto repair = battle.battleGetFirstAidStructureRepairPreview(healer, static_cast<EWallPart>(i));
		const Rank rank{false, 0, repair.repairedHP(), false};
		if(repair.repairedHP() <= 0 || (best && rank <= *best))
			continue;
		best = rank;
		action = BattleAction::makeDefend(healer);
		action->actionType = EActionType::STACK_HEAL;
		action->aimToHex(battle.wallPartToBattleHex(repair.part));
	}
	return action;
}
}
