/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "BattleActionProcessor.h"
#include "BattleTentRiders.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/HealingReceipt.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/PhysicalAffliction.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/spells/NewHorizonsPurify.h"
#include "../../lib/texts/MetaString.h"

namespace
{
void publishState(CGameHandler & handler, BattleID battleID, battle::CUnitState & state, int64_t hp = 0)
{
	BattleUnitsChanged pack;
	pack.battleID = battleID;
	UnitChanges changed(state.unitId(), UnitChanges::EOperation::UPDATE);
	changed.data = state.save();
	changed.healthDelta = hp;
	pack.changedStacks.push_back(std::move(changed));
	handler.sendAndApply(pack);
}
void removeEffects(CGameHandler & handler, BattleID battleID, uint32_t unit,
	const std::vector<Bonus> & removed)
{
	if(removed.empty())
		return;
	SetStackEffect pack;
	pack.battleID = battleID;
	pack.toRemove.emplace_back(unit, removed);
	handler.sendAndApply(pack);
}
void applySurgeon(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & patient)
{
	const auto affliction = physicalAfflictions::first(patient);
	if(!affliction)
		return;
	const auto battleID = battle.getBattle()->getBattleID();
	if(affliction->storedPoison)
	{
		auto changed = patient.acquireState();
		if(newHorizonsPurify::clearPhysicalPoison(changed.get()))
			publishState(handler, battleID, *changed);
	}
	else
		removeEffects(handler, battleID, patient.unitId(), physicalAfflictions::removalPlan(patient, *affliction));
	BattleLogMessage log;
	log.battleID = battleID;
	MetaString line;
	line.appendTextID("new-horizons.combat.tent.surgeon");
	line.replaceRawString(affliction->kind);
	patient.addNameReplacement(line, patient.getCount());
	log.lines.push_back(std::move(line));
	handler.sendAndApply(log);
}
}
bool BattleActionProcessor::applyFirstAidTentPatient(const CBattleInfoCallback & battle,
	const CStack * tent, const battle::Unit * patient, newHorizonsEquipment::TentTreatmentOrigin origin)
{
	if(!newHorizonsEquipment::eligibleTentPatient(battle, tent, patient)
		|| !battle.battleCanHealWithFirstAidTent(tent, patient))
		return false;
	const auto battleID = battle.getBattle()->getBattleID();
	const auto id = patient->unitId();
	const bool normal = battle.battleGetActivationOutputPercent(tent) == 100;
	const auto cleanse = newHorizonsEquipment::tentIntrinsicCleanse(battle, tent, patient);
	removeEffects(*gameHandler, battleID, id, cleanse.removed);
	patient = battle.battleGetUnitByID(id);
	if(cleanse.storedPoison)
	{
		auto changed = patient->acquireState();
		if(newHorizonsPurify::clearPhysicalPoison(changed.get()))
			publishState(*gameHandler, battleID, *changed);
		patient = battle.battleGetUnitByID(id);
	}
	const auto wounded = patient->getSurvivingMissingHealth();
	auto changed = patient->acquireState();
	const int treatmentPercent = origin == newHorizonsEquipment::TentTreatmentOrigin::TRIAGE ? 50 : 100;
	auto budget = battle.battleGetFirstAidCreatureHealingOutput(tent, patient, treatmentPercent);
	const auto receipt = changed->heal(budget, battle::livingPermanentHealingLevel(*patient), EHealPower::PERMANENT);
	if(receipt.healedHealthPoints > 0)
		publishState(*gameHandler, battleID, *changed, receipt.healedHealthPoints);
	const auto * owner = battle.battleGetOwnerHero(tent);
	patient = battle.battleGetUnitByID(id);
	if(normal && owner && patient->isLiving() && wounded > 0 && receipt.healedHealthPoints > 0
		&& newHorizonsQuartermaster::hasPerk(owner, newHorizonsQuartermaster::Perk::Surgeon))
		applySurgeon(*gameHandler, battle, *patient);
	if(normal)
	{
		patient = battle.battleGetUnitByID(id);
		newHorizonsEquipment::applyTentRider(*gameHandler, battle, tent, patient);
	}
	if(receipt.healedHealthPoints > 0)
	{
		BattleLogMessage log;
		log.battleID = battleID;
		MetaString line;
		line.appendTextID("new-horizons.combat.tent.restored");
		line.replaceNumber(receipt.healedHealthPoints);
		patient->addNameReplacement(line, patient->getCount());
		line.replaceNumber(receipt.resurrectedCount);
		log.lines.push_back(std::move(line));
		gameHandler->sendAndApply(log);
	}
	return true;
}

bool BattleActionProcessor::doFirstAidTentAction(const CBattleInfoCallback & battle,
	const CStack * tent, const battle::Unit * patient)
{
	const auto primaryID = patient ? patient->unitId() : 0;
	if(!applyFirstAidTentPatient(battle, tent, patient, newHorizonsEquipment::TentTreatmentOrigin::PRIMARY))
		return false;
	const auto * primary = battle.battleGetUnitByID(primaryID);
	const auto * secondary = battle.battleGetFirstAidTriageTarget(tent, primary);
	if(secondary)
		applyFirstAidTentPatient(battle, tent, secondary, newHorizonsEquipment::TentTreatmentOrigin::TRIAGE);
	return true;
}
