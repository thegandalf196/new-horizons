/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleBeastEffects.h"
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
}

void onActivation(CGameHandler & handler, const CBattleInfoCallback & battle, const CStack & stack,
	BattleUnitTurnReason reason)
{
	if(reason != BattleUnitTurnReason::TURN_QUEUE && reason != BattleUnitTurnReason::MORALE
		&& reason != BattleUnitTurnReason::AUTOMATIC_ACTION)
		return;
	if(stack.alive())
		digest(handler, battle, stack);
}
}
