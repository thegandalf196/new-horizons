/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTentRiders.h"
#include "../CGameHandler.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/HealingReceipt.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/texts/MetaString.h"

namespace newHorizonsEquipment
{
namespace
{
void publish(CGameHandler & handler, const CBattleInfoCallback & battle,
	battle::CUnitState & state, int64_t health = 0)
{
	BattleUnitsChanged change;
	change.battleID = battle.getBattle()->getBattleID();
	UnitChanges update(state.unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state.save();
	update.healthDelta = health;
	change.changedStacks.push_back(std::move(update));
	handler.sendAndApply(change);
}
}

void beginTentRecipientActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & patient, BattleUnitTurnReason reason)
{
	const auto & current = tentRiders(patient);
	if(current.empty())
		return;
	auto changed = patient.acquireState();
	const bool normal = reason == BattleUnitTurnReason::TURN_QUEUE || reason == BattleUnitTurnReason::AUTOMATIC_ACTION;
	if(normal)
		changed->tentRiders.beginNormal(changed->waiting);
	else
		changed->tentRiders.beginExtra();
	if(!changed->alive())
		changed->tentRiders.clear();
	if(changed->tentRiders != current)
		publish(handler, battle, *changed);
}

void completeTentRecipientActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & patient, bool waiting)
{
	if(tentRiders(patient).empty())
		return;
	auto changed = patient.acquireState();
	const auto before = changed->tentRiders;
	if(!changed->alive())
		changed->tentRiders.clear();
	else
		changed->tentRiders.completeNormal(waiting);
	if(before != changed->tentRiders)
		publish(handler, battle, *changed);
}

void expireTentOutgoingAtRoundEnd(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		if(!tentRiders(*unit).tonicArmed)
			continue;
		auto changed = unit->acquireState();
		changed->tentRiders.endRound();
		publish(handler, battle, *changed);
	}
}

void resolveTentTonic(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & attacker, uint32_t target, const BattleAttack & strike)
{
	if(!tentRiders(attacker).tonicArmed)
		return;
	int64_t removed = 0;
	for(const auto & hit : strike.bsa)
		if(hit.stackAttacked == target && !hit.isSecondary())
			removed += std::max<int64_t>(0, hit.damageAmount);
	if(removed <= 0)
		return;
	const auto * current = battle.battleGetUnitByID(attacker.unitId());
	if(!current)
		return;
	auto changed = current->acquireState();
	auto amount = tentTonicRestoration(changed->tentRiders, removed);
	changed->tentRiders.clear();
	battle::HealInfo receipt;
	if(amount > 0 && changed->alive())
		receipt = changed->heal(amount, battle::livingPermanentHealingLevel(*current), EHealPower::PERMANENT);
	publish(handler, battle, *changed, receipt.healedHealthPoints);
	if(receipt.healedHealthPoints <= 0)
		return;
	BattleLogMessage log;
	log.battleID = battle.getBattle()->getBattleID();
	auto line = MetaString::createFromTextID("new-horizons.combat.tent.tonicRestored");
	line.replaceNumber(receipt.healedHealthPoints);
	current->addNameReplacement(line, changed->getCount());
	line.replaceNumber(receipt.resurrectedCount);
	log.lines.push_back(std::move(line));
	handler.sendAndApply(log);
}
}
