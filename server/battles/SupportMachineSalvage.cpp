/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SupportMachineSalvage.h"
#include "../CGameHandler.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"

namespace supportMachineSalvage
{
namespace
{
constexpr int SALVAGE_CREW_MARKERS = 4;
constexpr int LEGACY_SALVAGE_CREW_MARKERS = 2;
const std::string SALVAGE_CREW_STACKING = "new-horizons:quartermaster:salvage-crew";

bool salvageCrewGranted(const battle::Unit & unit)
{
	return unit.hasBonus(Selector::type()(BonusType::STACK_HEALTH).And([](const Bonus * bonus)
	{
		return bonus->stacking == SALVAGE_CREW_STACKING;
	}));
}

void grantSalvageCrew(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & survivor)
{
	const auto battleID = battle.getBattle()->getBattleID();
	const int markers = newHorizonsQuartermaster::usesReinforcedMachines(battle.battleGetOwnerHero(&survivor))
		? SALVAGE_CREW_MARKERS : LEGACY_SALVAGE_CREW_MARKERS;
	const BonusSourceID quartermaster(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")));
	Bonus capacity(BonusDuration::ONE_BATTLE, BonusType::STACK_HEALTH, BonusSource::SECONDARY_SKILL,
		markers, quartermaster);
	capacity.stacking = SALVAGE_CREW_STACKING;
	SetStackEffect effect;
	effect.battleID = battleID;
	effect.toAdd.emplace_back(survivor.unitId(), std::vector<Bonus>{capacity});
	handler.sendAndApply(effect);

	const auto * updated = battle.battleGetUnitByID(survivor.unitId());
	if(!updated || !updated->alive())
		return;
	auto state = updated->acquireState();
	int64_t amount = markers;
	const auto healed = state->heal(amount, EHealLevel::HEAL, EHealPower::PERMANENT);
	BattleUnitsChanged pack;
	pack.battleID = battleID;
	UnitChanges changed(state->unitId(), UnitChanges::EOperation::UPDATE);
	changed.data = state->save();
	changed.healthDelta = healed.healedHealthPoints;
	pack.changedStacks.push_back(std::move(changed));
	handler.sendAndApply(pack);
}
}

void resolve(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	const auto * info = battle.getBattle();
	if(!info)
		return;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto * hero = info->getSideHero(side);
		if(!hero || hero->getCapabilityRules()["rulesetVersion"].Integer() < 3
			|| !newHorizonsQuartermaster::hasPerk(hero, newHorizonsQuartermaster::Perk::SalvageCrew))
			continue;
		const auto machines = battle.battleGetUnitsIf([side](const battle::Unit * unit)
		{
			return unit->unitSide() == side && supportMachineMarkers::isMarkerMachine(*unit);
		});
		const bool destroyedNow = std::ranges::any_of(machines, [info](const battle::Unit * unit)
		{
			return !unit->alive() && info->machineMarkedThisAction(unit->unitId());
		});
		if(!destroyedNow)
			continue;
		for(const auto * survivor : machines)
			if(survivor->alive() && !salvageCrewGranted(*survivor))
				grantSalvageCrew(handler, battle, *survivor);
	}
}
}
