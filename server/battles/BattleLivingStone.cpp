/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleLivingStone.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/battle/UnitShieldState.h"
#include "../../lib/battle/resistance/DamageClassification.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"

namespace battleLivingStone
{
void afterPetrify(CGameHandler & game, const CBattleInfoCallback & battle, const battle::Unit & basilisks, const CStack & target)
{
	const int64_t kills = hazardousBeasts::livingStoneKills(basilisks, target);
	if(kills <= 0)
		return;
	// Whole creatures turn to stone for good: no Resistance, no remains, and not a hit. The update
	// carries no Health delta, because a loss ends the effects that last until being attacked and
	// the rest of the stack must stay petrified.
	auto state = target.acquireState();
	const int32_t before = state->getCount();
	int64_t amount = hazardousBeasts::livingStoneHealth(target, kills);
	const battle::DamageContext context{battle::DamageClass::UNCLASSIFIED, battle::DamageOrigin::CREATURE_ABILITY};
	state->damageWithContext(amount, true, battle::DamageProvenance::OTHER, context);
	const int32_t killed = before - state->getCount();
	UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	changed.changedStacks.push_back(std::move(update));
	game.sendAndApply(changed);

	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	MetaString line;
	line.appendRawString("Living Stone: ");
	line.appendNumber(killed);
	line.appendRawString(killed == 1 ? " %s turns to stone for good." : " %s turn to stone for good.");
	target.addNameReplacement(line, killed);
	message.lines.push_back(std::move(line));
	game.sendAndApply(message);
}
}
