/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemRoundEffects.h"

#include "../CGameHandler.h"

#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/HealingReceipt.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"

namespace itemRoundEffects
{
namespace
{
/// A stack that has risen carries the effect itself, from no item: no other stack of its side follows.
bool hasRisen(const battle::Unit & unit)
{
	return unit.hasBonus(Selector::type()(BonusType::FIRST_FALLEN_RISES).And(Selector::sourceTypeSel(BonusSource::OTHER)));
}

bool placeIsFree(const CBattleInfoCallback & battle, const battle::Unit & fallen)
{
	return std::ranges::all_of(fallen.getHexes(), [&](const BattleHex & hex)
	{
		return battle.battleGetUnitsIf([&](const battle::Unit * other)
		{
			return other != &fallen && other->isValidTarget(false) && other->coversPos(hex);
		}).empty();
	});
}

void raiseFirstFallen(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side)
{
	const auto units = battle.battleGetUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && !unit->isSummoned() && !unit->isClone() && !unit->isGhost()
			&& unit->hasBonusOfType(BonusType::FIRST_FALLEN_RISES);
	});
	if(std::ranges::any_of(units, [](const auto * unit) { return hasRisen(*unit); }))
		return;
	const auto fallen = std::ranges::find_if(units, [&battle](const auto * unit)
	{
		return !unit->alive() && placeIsFree(battle, *unit);
	});
	if(fallen == units.end())
		return;
	const auto & unit = **fallen;
	auto state = unit.acquireState();
	const int64_t percent = std::clamp(unit.valOfBonuses(BonusType::FIRST_FALLEN_RISES), 0, 100);
	int64_t health = std::max<int64_t>(1, unit.unitBaseAmount() * percent / 100) * unit.getMaxHealth();
	const auto receipt = state->heal(health, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	if(receipt.healedHealthPoints <= 0)
		return;
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	UnitChanges update(unit.unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	update.healthDelta = receipt.healedHealthPoints;
	changed.changedStacks.push_back(std::move(update));
	handler.sendAndApply(changed);

	SetStackEffect marker;
	marker.battleID = changed.battleID;
	marker.toAdd.emplace_back(unit.unitId(), std::vector<Bonus>{Bonus(BonusDuration::ONE_BATTLE,
		BonusType::FIRST_FALLEN_RISES, BonusSource::OTHER, 0, BonusSourceID())});
	handler.sendAndApply(marker);

	BattleLogMessage message;
	message.battleID = changed.battleID;
	MetaString line;
	line.appendTextID("new-horizons.artifact.firstFallenRises");
	line.replaceNumber(state->getCount());
	line.replaceName(unit.creatureId(), state->getCount());
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}
}

void beginRound(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		raiseFirstFallen(handler, battle, side);
}
}
