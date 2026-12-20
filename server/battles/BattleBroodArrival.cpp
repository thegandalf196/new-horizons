/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleBroodArrival.h"
#include "../CGameHandler.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/AccessibilityInfo.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"

namespace battleBroodArrival
{
namespace
{
BattleHex nestBeside(const CBattleInfoCallback & battle, const battle::Unit & anchor, const Brood & brood)
{
	const auto * creature = brood.creature.toCreature();
	if(!creature)
		return BattleHex::INVALID;
	const auto accessibility = battle.getAccessibility();
	for(const auto & hex : anchor.getSurroundingHexes())
		if(hex.isAvailable() && accessibility.accessible(hex, creature->isDoubleWide(), brood.side))
			return hex;
	return BattleHex::INVALID;
}

void grow(CGameHandler & handler, BattleID battleID, const battle::Unit & existing, int64_t count)
{
	auto state = existing.acquireState();
	int64_t health = count * state->getMaxHealth();
	state->heal(health, EHealLevel::OVERHEAL, EHealPower::PERMANENT);
	UnitChanges grown(existing.unitId(), UnitChanges::EOperation::UPDATE);
	grown.data = state->save();
	grown.healthDelta = health;
	BattleUnitsChanged changed;
	changed.battleID = battleID;
	changed.changedStacks.push_back(std::move(grown));
	handler.sendAndApply(changed);
}

void form(CGameHandler & handler, const CBattleInfoCallback & battle, const Brood & brood, BattleHex nest, int64_t count)
{
	const auto battleID = battle.getBattle()->getBattleID();
	battle::UnitInfo info;
	info.id = battle.battleNextUnitId();
	info.count = static_cast<int32_t>(std::min<int64_t>(count, std::numeric_limits<int32_t>::max()));
	info.type = brood.creature;
	info.side = brood.side;
	info.position = nest;
	info.summoned = true; // temporary: it leaves with the battle
	BattleUnitsChanged added;
	added.battleID = battleID;
	added.changedStacks.emplace_back(info.id, UnitChanges::EOperation::ADD);
	info.save(added.changedStacks.back().data);
	handler.sendAndApply(added);
	const auto * formed = battle.battleGetUnitByID(info.id);
	if(!formed)
		return;
	SetStackEffect marked;
	marked.battleID = battleID;
	marked.toAdd.push_back({info.id, {hazardousBeasts::broodRecord(*formed, brood.marker, brood.key)}});
	handler.sendAndApply(marked);
}
}

const battle::Unit * living(const CBattleInfoCallback & battle, beastAbility::Ability marker, uint32_t key)
{
	const auto found = battle.battleGetUnitsIf([marker, key](const battle::Unit * unit)
	{
		const auto recorded = hazardousBeasts::broodKey(*unit, marker);
		return unit->alive() && recorded && *recorded == key;
	});
	return found.empty() ? nullptr : found.front();
}

bool arrive(CGameHandler & handler, const CBattleInfoCallback & battle, const Brood & brood,
	const battle::Unit & anchor, int64_t count)
{
	if(count <= 0)
		return true;
	if(const auto * existing = living(battle, brood.marker, brood.key))
	{
		grow(handler, battle.getBattle()->getBattleID(), *existing, count);
		return true;
	}
	const auto nest = nestBeside(battle, anchor, brood);
	if(!nest.isValid())
		return false;
	form(handler, battle, brood, nest, count);
	return true;
}
}
