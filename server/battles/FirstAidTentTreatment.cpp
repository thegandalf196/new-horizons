/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "../CGameHandler.h"
#include "../../lib/CRandomGenerator.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/HealingReceipt.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/tentActions/TentActionPlan.h"
#include "../../lib/battle/tentActions/WitchHutSpells.h"
#include "TentActionAnimations.h"
#include "TentMultiTargetExecution.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/spells/AbilityCaster.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/texts/MetaString.h"
#include "../../lib/texts/PercentageFormatting.h"

namespace
{
using tentActions::Kind;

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

void log(CGameHandler & handler, BattleID battleID, MetaString line)
{
	BattleLogMessage message;
	message.battleID = battleID;
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}

/// The log names the deployed Tent; a plain Tent keeps the creature name.
MetaString tentLine(const char * key, const tentActions::Context & context)
{
	auto line = MetaString::createFromTextID(key);
	if(const auto * variant = newHorizonsEquipment::deployedMachineVariant(context.hero, *context.healer))
		line.replaceName(variant->getId());
	else
		line.replaceNamePlural(CreatureID(CreatureID::FIRST_AID_TENT));
	return line;
}

void treat(CGameHandler & handler, const tentActions::Context & context, const tentActions::Plan & plan,
	const battle::Unit & patient)
{
	const auto battleID = context.battle->getBattle()->getBattleID();
	tentActions::playSpellAffect(handler, battleID, SpellID::FRENZY,
		{{static_cast<int32_t>(patient.unitId()), patient.getPosition()}});
	auto changed = patient.acquireState();
	auto budget = plan.healBudget;
	const auto receipt = changed->heal(budget, battle::livingPermanentHealingLevel(patient), EHealPower::PERMANENT);
	if(receipt.healedHealthPoints <= 0)
		return;
	tentActions::playSpellAffect(handler, battleID, SpellID::CURE,
		{{static_cast<int32_t>(patient.unitId()), patient.getPosition()}});
	publishState(handler, battleID, *changed, receipt.healedHealthPoints);
	auto line = tentLine("new-horizons.combat.tent.treated", context);
	line.replaceNumber(receipt.healedHealthPoints);
	patient.addNameReplacement(line, changed->getCount());
	line.replaceNumber(receipt.resurrectedCount);
	log(handler, battleID, std::move(line));
}

void cleanse(CGameHandler & handler, const tentActions::Context & context, const tentActions::Plan & plan,
	const battle::Unit & patient)
{
	const auto battleID = context.battle->getBattle()->getBattleID();
	tentActions::playSpellAffect(handler, battleID, SpellID::DISPEL,
		{{static_cast<int32_t>(patient.unitId()), patient.getPosition()}});
	SetStackEffect removal;
	removal.battleID = battleID;
	removal.toRemove.emplace_back(patient.unitId(), plan.cleansedBonuses);
	handler.sendAndApply(removal);
	int32_t returned = 0;
	if(plan.mana > 0 && context.hero)
	{
		const auto before = context.hero->getNormalSpellPoints();
		handler.restoreSpellPoints(context.hero->id, plan.mana);
		returned = std::max(0, context.hero->getNormalSpellPoints() - before);
	}
	auto line = tentLine("new-horizons.combat.tent.cleansed", context);
	line.replaceName(plan.cleansedSpell);
	patient.addNameReplacement(line, patient.getCount());
	line.replaceNumber(returned);
	log(handler, battleID, std::move(line));
}

void castBuff(CGameHandler & handler, const tentActions::Context & context, const battle::Unit & patient)
{
	const auto spellPower = static_cast<int>(tentActions::scalePercent(
		tentActions::witchHutSpellPower(context.supply), context.outputPercent));
	const auto buffs = tentActions::witchHutBuffs(*context.battle, *context.healer, patient, spellPower);
	if(buffs.empty())
		return;
	const auto choice = buffs.size() == 1 ? 0
		: handler.getRandomGenerator().nextInt(static_cast<int>(buffs.size()) - 1);
	const auto spell = buffs.at(choice);
	spells::AbilityCaster caster(context.healer, 1);
	spells::BattleCast cast(context.battle, &caster, spells::Mode::PASSIVE, spell.toSpell());
	tentActions::configureWitchHutCast(cast, spellPower);
	cast.castIfPossible(handler.spellcastEnvironment(), spells::Target{spells::Destination(&patient)});
	auto line = tentLine("new-horizons.combat.tent.buff", context);
	line.replaceName(spell);
	patient.addNameReplacement(line, patient.getCount());
	log(handler, context.battle->getBattle()->getBattleID(), std::move(line));
}

void giveTonic(CGameHandler & handler, const tentActions::Context & context, const tentActions::Plan & plan,
	const battle::Unit & patient)
{
	const auto battleID = context.battle->getBattle()->getBattleID();
	tentActions::playSpellAffect(handler, battleID, SpellID::FRENZY,
		{{static_cast<int32_t>(patient.unitId()), patient.getPosition()}});
	auto changed = patient.acquireState();
	changed->tentRiders = plan.tonic;
	publishState(handler, battleID, *changed);
	auto line = tentLine("new-horizons.combat.tent.tonic", context);
	patient.addNameReplacement(line, patient.getCount());
	line.replaceRawString(TextOperations::formatBasisPoints(plan.tonic.tonicBasisPoints));
	line.replaceNumber(plan.tonic.tonicCapHP);
	log(handler, battleID, std::move(line));
}
}

bool BattleActionProcessor::doFirstAidTentAction(const CBattleInfoCallback & battle,
	const CStack * tent, const battle::Target & target)
{
	const auto context = tentActions::context(battle, tent);
	if(!context || target.empty())
		return false;
	if(tentActions::isMultiTargetKind(context->kind))
		return tentActions::executeMultiTarget(*gameHandler, *context, target);
	const battle::Unit * patient = target.front().unitValue
		? target.front().unitValue : battle.battleGetUnitByPos(target.front().hexValue);
	if(!patient)
		return false;
	const auto plan = tentActions::plan(*context, *patient);
	if(!plan.legal())
	{
		gameHandler->complain("The First Aid Tent cannot act on this stack.");
		return false;
	}
	const auto id = patient->unitId();
	if(plan.kind == Kind::ARCANE_WARD)
		cleanse(*gameHandler, *context, plan, *patient);
	else if(plan.kind == Kind::SHAMAN_TONIC)
		giveTonic(*gameHandler, *context, plan, *patient);
	else
		treat(*gameHandler, *context, plan, *patient);
	if(plan.kind == Kind::WITCH_HUT)
		if(const auto * treated = battle.battleGetUnitByID(id); treated && treated->alive())
			castBuff(*gameHandler, *context, *treated);
	return true;
}
