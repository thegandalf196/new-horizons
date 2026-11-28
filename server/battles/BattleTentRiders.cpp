/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTentRiders.h"
#include "../CGameHandler.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/texts/MetaString.h"
#include <algorithm>

namespace newHorizonsEquipment
{
namespace
{
Bonus riderBonus(BonusType type, int value, const char * kind)
{
	Bonus bonus(BonusDuration::PERMANENT, type, BonusSource::OTHER, value,
		BonusSourceID(ArtifactID(ArtifactID::FIRST_AID_TENT)));
	JsonNode parameters;
	parameters["equipmentTentRider"].String() = kind;
	bonus.parameters = std::make_shared<BonusParameters>(std::move(parameters));
	bonus.stacking = "new-horizons:equipment." + std::string(kind);
	return bonus;
}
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
void refreshBonuses(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & patient)
{
	const auto & state = tentRiders(patient);
	std::vector<Bonus> removed;
	const auto bonuses = patient.getUnstackedBonuses(Selector::all);
	for(const auto & bonus : *bonuses)
		if(isTentRiderBonus(bonus.get()))
			removed.push_back(*bonus);
	std::vector<Bonus> added;
	if(state.hutReductionBasisPoints > 0)
		added.push_back(riderBonus(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
			state.hutReductionBasisPoints, "hut"));
	if(state.painReturnBasisPoints > 0)
	{
		auto pain = riderBonus(BonusType::COMBAT_EVENT_TRIGGER,
			state.painReturnBasisPoints / 100 + (state.painReturnBasisPoints % 100 != 0 ? 1 : 0), "painAltar");
		pain.subtype = BonusSubtypeID(ScriptID(ScriptID::decode("core:fireShield")));
		pain.stacking = "fireShield";
		auto parameters = pain.parameters->toCustom<JsonNode>();
		parameters["painReturnBasisPoints"].Integer() = state.painReturnBasisPoints;
		pain.parameters = std::make_shared<BonusParameters>(std::move(parameters));
		added.push_back(std::move(pain));
	}
	if(removed.empty() && added.empty())
		return;
	SetStackEffect effects;
	effects.battleID = battle.getBattle()->getBattleID();
	if(!removed.empty()) effects.toRemove.emplace_back(patient.unitId(), std::move(removed));
	if(!added.empty()) effects.toAdd.emplace_back(patient.unitId(), std::move(added));
	handler.sendAndApply(effects);
}
}

void applyTentRider(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit * healer, const battle::Unit * patient)
{
	if(!eligibleTentPatient(battle, healer, patient) || battle.battleGetActivationOutputPercent(healer) != 100)
		return;
	const auto * hero = battle.battleGetOwnerHero(healer);
	const auto siege = hero ? hero->getSiegeCapabilities() : std::nullopt;
	const auto grant = tentRiderGrant(manufacture(hero, ArtifactPosition::MACH3), siege ? std::max(0, siege->siegeRating) : 0);
	if(grant.empty())
		return;
	auto projected = tentRiders(*patient);
	if(!grantTentRider(projected, grant))
		return;
	auto changed = patient->acquireState();
	changed->tentRiders = projected;
	publish(handler, battle, *changed);
	refreshBonuses(handler, battle, *patient);
}

void beginTentRecipientActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & patient, BattleUnitTurnReason reason)
{
	const auto & current = tentRiders(patient);
	if(current.empty())
		return;
	auto changed = patient.acquireState();
	const bool normal = reason == BattleUnitTurnReason::TURN_QUEUE || reason == BattleUnitTurnReason::AUTOMATIC_ACTION;
	int64_t healed = 0;
	if(normal)
	{
		auto budget = changed->tentRiders.beginNormal(changed->waiting);
		if(budget > 0 && changed->alive())
			healed = changed->heal(budget, EHealLevel::HEAL, EHealPower::PERMANENT).healedHealthPoints;
	}
	else
		changed->tentRiders.beginExtra();
	if(!changed->alive())
		changed->tentRiders.clear();
	if(changed->tentRiders == current && healed == 0)
		return;
	publish(handler, battle, *changed, healed);
	refreshBonuses(handler, battle, patient);
	if(healed > 0)
	{
		BattleLogMessage log;
		log.battleID = battle.getBattle()->getBattleID();
		MetaString line;
		line.appendRawString("Grove Sanctuary restores ");
		line.appendNumber(healed);
		line.appendRawString(" HP to ");
		line.appendName(patient.creatureId(), patient.getCount());
		line.appendRawString(".");
		log.lines.push_back(std::move(line));
		handler.sendAndApply(log);
	}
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
	if(before == changed->tentRiders)
		return;
	publish(handler, battle, *changed);
	refreshBonuses(handler, battle, patient);
}

void expireTentOutgoingAtRoundEnd(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		const auto & current = tentRiders(*unit);
		if(current.apothecaryBasisPoints == 0 && current.yurtBasisPoints == 0 && !current.outgoingArmed
			&& !current.normalActivation && !current.selectedAttack && current.primaryTarget == 0)
			continue;
		auto changed = unit->acquireState();
		const auto before = changed->tentRiders;
		changed->tentRiders.endRound();
		if(before != changed->tentRiders)
			publish(handler, battle, *changed);
	}
}

void beginTentChosenAttack(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & source, uint32_t target)
{
	const auto & current = tentRiders(source);
	if(!current.normalActivation || !current.outgoingArmed || current.selectedAttack)
		return;
	auto changed = source.acquireState();
	auto & state = changed->tentRiders;
	state.selectedAttack = true;
	state.primaryTarget = target;
	publish(handler, battle, *changed);
}
void completeTentPrimaryStrike(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & source)
{
	const auto & current = tentRiders(source);
	if(!current.normalActivation || !current.outgoingArmed || current.apothecaryBasisPoints == 0)
		return;
	auto changed = source.acquireState();
	changed->tentRiders.apothecaryBasisPoints = 0;
	publish(handler, battle, *changed);
}
}
