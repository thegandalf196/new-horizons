/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentMultiTargetExecution.h"
#include "TentActionAnimations.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleDisplacementCause.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/HealingReceipt.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/tentActions/TentMultiTargetPlan.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/texts/MetaString.h"
#include "../../lib/battle/resistance/DamageClassification.h"
#include <algorithm>

namespace tentActions
{
namespace
{
void publishUnitState(CGameHandler & handler, BattleID battleID, battle::CUnitState & state, int64_t healthDelta = 0)
{
	BattleUnitsChanged pack;
	pack.battleID = battleID;
	UnitChanges changed(state.unitId(), UnitChanges::EOperation::UPDATE);
	changed.data = state.save();
	changed.healthDelta = healthDelta;
	pack.changedStacks.push_back(std::move(changed));
	handler.sendAndApply(pack);
}

void emitLog(CGameHandler & handler, BattleID battleID, MetaString line)
{
	BattleLogMessage message;
	message.battleID = battleID;
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}

MetaString tentHeader(const char * key, const Context & context)
{
	auto line = MetaString::createFromTextID(key);
	if(const auto * variant = newHorizonsEquipment::deployedMachineVariant(context.hero, *context.healer))
		line.replaceName(variant->getId());
	else
		line.replaceNamePlural(CreatureID(CreatureID::FIRST_AID_TENT));
	return line;
}

battle::HealInfo applyHealEntry(CGameHandler & handler, const Context & context, const HealEntry & entry, bool logLine)
{
	const auto battleID = context.battle->getBattle()->getBattleID();
	const auto * unit = context.battle->battleGetUnitByID(entry.unitId);
	if(!unit || !unit->alive())
		return {};
	auto changed = unit->acquireState();
	int64_t budget = entry.healBudget;
	const auto receipt = changed->heal(budget, battle::livingPermanentHealingLevel(*unit), EHealPower::PERMANENT);
	if(receipt.healedHealthPoints <= 0)
		return {};
	publishUnitState(handler, battleID, *changed, receipt.healedHealthPoints);
	if(logLine)
	{
		auto line = tentHeader("new-horizons.combat.tent.treated", context);
		line.replaceNumber(receipt.healedHealthPoints);
		unit->addNameReplacement(line, changed->getCount());
		line.replaceNumber(receipt.resurrectedCount);
		emitLog(handler, battleID, std::move(line));
	}
	return receipt;
}

void executePainAltar(CGameHandler & handler, const Context & context, const MultiTargetPlan & plan)
{
	const auto battleID = context.battle->getBattle()->getBattleID();
	const auto * donor = context.battle->battleGetUnitByID(plan.donorUnitId);
	if(!donor || !donor->alive() || plan.heals.empty())
		return;
	const auto * recipient = context.battle->battleGetUnitByID(plan.heals.front().unitId);
	if(!recipient || !recipient->alive())
		return;

	const auto receipt = applyHealEntry(handler, context, plan.heals.front(), false);
	if(receipt.healedHealthPoints <= 0)
		return;
	const int64_t maxSacrifice = std::max<int64_t>(0, donor->getShadowGiftCurrentHealth() - 1);
	int64_t sacrifice = std::min(maxSacrifice, painAltarSacrifice(receipt.healedHealthPoints));
	playSpellAffect(handler, battleID, SpellID::SACRIFICE,
		{{static_cast<int32_t>(donor->unitId()), donor->getPosition()}}, true, true);
	playSpellAffect(handler, battleID, SpellID::SACRIFICE,
		{{static_cast<int32_t>(recipient->unitId()), recipient->getPosition()}}, false, false);
	if(sacrifice > 0)
	{
		auto donorState = donor->acquireState();
		int64_t applied = sacrifice;
		donorState->damageShadowGiftSacrifice(applied);
		sacrifice = applied;
		publishUnitState(handler, battleID, *donorState, -sacrifice);
	}
	auto line = tentHeader("new-horizons.combat.tent.painAltar", context);
	line.replaceNumber(sacrifice);
	donor->addNameReplacement(line, donor->getCount());
	line.replaceNumber(receipt.healedHealthPoints);
	recipient->addNameReplacement(line, recipient->getCount());
	line.replaceNumber(receipt.resurrectedCount);
	emitLog(handler, battleID, std::move(line));
}

void executeFumeDamages(CGameHandler & handler, const Context & context, const MultiTargetPlan & plan)
{
	if(plan.damages.empty())
		return;
	const auto battleID = context.battle->getBattle()->getBattleID();
	StacksInjured injury;
	injury.battleID = battleID;
	std::vector<std::tuple<uint32_t, int64_t, int32_t>> logEntries;
	for(const auto & entry : plan.damages)
	{
		const auto * unit = context.battle->battleGetUnitByID(entry.unitId);
		if(!unit || !unit->alive())
			continue;
		auto hitState = unit->acquireState();
		BattleStackAttacked hit;
		hit.attackerID = context.healer->unitId();
		hit.stackAttacked = unit->unitId();
		hit.flags = BattleStackAttacked::SPELL_EFFECT;
		hit.damageAmount = entry.damage;
		const battle::DamageContext damageCtx{battle::DamageClass::MAGICAL, battle::DamageOrigin::CREATURE_ABILITY};
		CStack::prepareAttacked(hit, handler.getRandomGenerator(), hitState, battle::damageKind(damageCtx), false, false,
			battle::DamageProvenance::OTHER, nullptr, &damageCtx);
		logEntries.emplace_back(unit->unitId(), hit.damageAmount, hit.killedAmount);
		injury.stacks.push_back(std::move(hit));
	}
	if(!injury.stacks.empty())
		handler.sendAndApply(injury);
	for(const auto & [unitId, dealt, killed] : logEntries)
	{
		const auto * unit = context.battle->battleGetUnitByID(unitId);
		if(!unit)
			continue;
		auto line = tentHeader("new-horizons.combat.tent.fumesDamaged", context);
		line.replaceNumber(dealt);
		unit->addNameReplacement(line, unit->getCount() + killed);
		emitLog(handler, battleID, std::move(line));
	}
}

void executeApothecaryRelocation(CGameHandler & handler, const Context & context, const MultiTargetPlan & plan)
{
	if(!plan.relocateTo.isValid())
		return;
	const auto * patient = context.battle->battleGetUnitByID(plan.patientUnitId);
	if(!patient || !patient->alive() || patient->isGhost())
		return;
	const auto battleID = context.battle->getBattle()->getBattleID();
	playSpellSound(handler, battleID, SpellID::TELEPORT);
	BattleStackMoved movement;
	movement.battleID = battleID;
	movement.stack = patient->unitId();
	movement.tilesToMove.insert(plan.relocateTo);
	movement.distance = 0;
	movement.teleporting = true;
	movement.displacementCause = BattleDisplacementCause::NON_MAGICAL;
	handler.sendAndApply(movement);
	auto line = tentHeader("new-horizons.combat.tent.relocated", context);
	patient->addNameReplacement(line, patient->getCount());
	emitLog(handler, battleID, std::move(line));
}
}

bool executeMultiTarget(CGameHandler & handler, const Context & context, const battle::Target & target)
{
	const auto plan = planMultiTarget(context, target);
	if(!plan.legal())
	{
		handler.complain("The First Aid Tent cannot act on this target.");
		return false;
	}
	if(plan.kind == Kind::PAIN_ALTAR)
	{
		executePainAltar(handler, context, plan);
		return true;
	}
	const auto battleID = context.battle->getBattle()->getBattleID();
	if(plan.kind == Kind::EMBALMERS_PAVILION)
		playSpellHitHex(handler, battleID, SpellID::DEATH_CLOUD, plan.centerHex);
	std::vector<BattleAnimationPlayed::Target> healedTargets;
	for(const auto & entry : plan.heals)
	{
		const auto * unit = context.battle->battleGetUnitByID(entry.unitId);
		const auto pos = unit ? unit->getPosition() : BattleHex();
		const auto receipt = applyHealEntry(handler, context, entry, true);
		if(receipt.healedHealthPoints > 0 && pos.isValid())
			healedTargets.push_back({static_cast<int32_t>(entry.unitId), pos});
	}
	if(plan.kind != Kind::EMBALMERS_PAVILION && !healedTargets.empty())
		playSpellAffect(handler, battleID, SpellID::CURE, healedTargets);
	if(plan.kind == Kind::EMBALMERS_PAVILION)
		executeFumeDamages(handler, context, plan);
	else if(plan.kind == Kind::SHADOW_APOTHECARY)
		executeApothecaryRelocation(handler, context, plan);
	return true;
}
}
