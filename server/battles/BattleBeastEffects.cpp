/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleBeastEffects.h"
#include "BattleBroodArrival.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"

namespace battleBeastEffects
{
namespace
{
void digest(CGameHandler & handler, const CBattleInfoCallback & battle, const CStack & gnolls)
{
	const int64_t eaten = hazardousBeasts::feast(gnolls);
	if(eaten <= 0)
		return;
	const auto battleID = battle.getBattle()->getBattleID();
	SetStackEffect spent;
	spent.battleID = battleID;
	spent.toRemove.push_back({gnolls.unitId(), {hazardousBeasts::feastRecord(gnolls, eaten)}});
	handler.sendAndApply(spent);

	int64_t health = eaten / 1000;
	auto state = gnolls.acquireState();
	const int32_t before = state->getCount();
	state->heal(health, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	if(health <= 0)
		return;
	UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	update.healthDelta = health;
	BattleUnitsChanged changed;
	changed.battleID = battleID;
	changed.changedStacks.push_back(std::move(update));
	handler.sendAndApply(changed);

	BattleLogMessage message;
	message.battleID = battleID;
	MetaString line;
	line.appendRawString("Cannibalism: %s devour the fallen and regain ");
	gnolls.addNameReplacement(line, gnolls.getCount());
	line.appendNumber(health);
	line.appendRawString(" Health");
	if(const int32_t restored = state->getCount() - before; restored > 0)
	{
		line.appendRawString(", ");
		line.appendNumber(restored);
		line.appendRawString(" of them back on their feet");
	}
	line.appendRawString(".");
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}

void send(CGameHandler & handler, BattleID battleID, uint32_t unit, std::vector<Bonus> add, std::vector<Bonus> remove)
{
	SetStackEffect records;
	records.battleID = battleID;
	if(!remove.empty())
		records.toRemove.push_back({unit, std::move(remove)});
	if(!add.empty())
		records.toAdd.push_back({unit, std::move(add)});
	handler.sendAndApply(records);
}

void hatch(CGameHandler & handler, const CBattleInfoCallback & battle, const CStack & wyverns)
{
	if(!hazardousBeasts::clutchPending(wyverns))
		return;
	const auto battleID = battle.getBattle()->getBattleID();
	const int64_t count = hazardousBeasts::hatchCount(wyverns);
	const int64_t before = hazardousBeasts::hatched(wyverns);
	if(count <= 0)
	{
		send(handler, battleID, wyverns.unitId(), {}, {hazardousBeasts::clutchRecord(wyverns)});
		return;
	}
	const battleBroodArrival::Brood brood{beastAbility::Ability::OVIPOSITION_BROOD, wyverns.unitId(),
		wyverns.creatureId(), wyverns.unitSide()};
	if(!battleBroodArrival::arrive(handler, battle, brood, wyverns, count))
		return; // no room beside them: the eggs wait for the next activation
	std::vector<Bonus> spent{hazardousBeasts::clutchRecord(wyverns)};
	if(before > 0)
		spent.push_back(hazardousBeasts::hatchedRecord(wyverns, before));
	send(handler, battleID, wyverns.unitId(), {hazardousBeasts::hatchedRecord(wyverns, before + count)}, spent);

	BattleLogMessage message;
	message.battleID = battleID;
	MetaString line;
	line.appendRawString("Oviposition: ");
	line.appendNumber(count);
	line.appendRawString(" %s hatch beside their parents.");
	wyverns.addNameReplacement(line, count);
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}
}

void onHold(CGameHandler & handler, const CBattleInfoCallback & battle, const CStack & stack)
{
	if(!hazardousBeasts::laysEggs(stack) || hazardousBeasts::clutchPending(stack) || hazardousBeasts::hatchCount(stack) <= 0)
		return;
	const auto battleID = battle.getBattle()->getBattleID();
	send(handler, battleID, stack.unitId(), {hazardousBeasts::clutchRecord(stack)}, {});
	BattleLogMessage message;
	message.battleID = battleID;
	MetaString line;
	line.appendRawString("Oviposition: %s lay eggs; they hatch at their next activation.");
	stack.addNameReplacement(line);
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}

void onActivation(CGameHandler & handler, const CBattleInfoCallback & battle, const CStack & stack,
	BattleUnitTurnReason reason)
{
	if(reason != BattleUnitTurnReason::TURN_QUEUE && reason != BattleUnitTurnReason::MORALE
		&& reason != BattleUnitTurnReason::AUTOMATIC_ACTION)
		return;
	if(!stack.alive())
		return;
	digest(handler, battle, stack);
	hatch(handler, battle, stack);
}
}
