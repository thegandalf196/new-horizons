/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentActionPlan.h"
#include "WitchHutSpells.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../FirstAidTreatment.h"
#include "../HealingReceipt.h"
#include "../IBattleState.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsSupportEquipment.h"
#include "../NewHorizonsTentRiders.h"
#include "../SpellGroupChronology.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../spells/NewHorizonsPurify.h"
#include <algorithm>
#include <limits>

namespace tentActions
{
namespace
{
bool eligible(const Context & context, const battle::Unit & patient)
{
	if(!newHorizonsEquipment::eligibleTentPatient(*context.battle, context.healer, &patient))
		return false;
	if(context.kind == Kind::HOSPITALLER)
		return patient.isLiving();
	if(context.kind == Kind::SHAMAN_TONIC)
		return newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&patient);
	return true;
}

void previewTreatment(const Context & context, const battle::Unit & patient, Plan & result)
{
	const auto own = ownTreatmentBudget(context, patient);
	result.healBudget = own ? *own
		: context.battle->battleGetFirstAidCreatureHealingOutput(context.healer, &patient);
	if(result.healBudget <= 0)
		return;
	const auto wounds = patient.getSurvivingMissingHealth();
	auto state = patient.acquireState();
	auto budget = result.healBudget;
	const auto healed = state->heal(budget, battle::livingPermanentHealingLevel(patient), EHealPower::PERMANENT);
	result.survivorHealedHP = std::min(healed.healedHealthPoints, wounds);
	result.restoredHP = healed.healedHealthPoints - result.survivorHealedHP;
	result.restoredCount = healed.resurrectedCount;
}

void previewCleanse(const Context & context, const battle::Unit & patient, Plan & result)
{
	std::tie(result.cleansedSpell, result.cleansedBonuses) = arcaneWardCleanse(*context.battle, patient);
	if(result.cleansedBonuses.empty() || !context.hero)
		return;
	const auto gain = scalePercent(arcaneWardMana(context.supply), context.outputPercent);
	const auto room = std::max<int64_t>(0, int64_t{context.hero->manaLimit()} - context.hero->getNormalSpellPoints());
	result.mana = static_cast<int32_t>(std::min(gain, room));
}

void previewTonic(const Context & context, const battle::Unit & patient, Plan & result)
{
	result.tonic = newHorizonsEquipment::tentRiders(patient);
	const auto grant = newHorizonsEquipment::tentTonicGrant(context.supply, context.outputPercent,
		restorationPercent(context, patient));
	result.tonicImproved = newHorizonsEquipment::grantTentTonic(result.tonic, grant);
	const auto capacity = patient.healingCapacity(std::numeric_limits<int64_t>::max(),
		battle::livingPermanentHealingLevel(patient), EHealPower::PERMANENT);
	result.tonicValue = result.tonicImproved ? std::min(result.tonic.tonicCapHP, capacity) : 0;
}
}

std::optional<Context> context(const CBattleInfoCallback & battle, const battle::Unit * healer)
{
	if(!healer || !healer->isFirstAidTent() || !healer->alive())
		return std::nullopt;
	Context result;
	result.battle = &battle;
	result.healer = healer;
	result.hero = battle.battleGetOwnerHero(healer);
	if(!newHorizonsEquipment::usesSharedTentTreatment(result.hero))
		return std::nullopt;
	result.faction = newHorizonsEquipment::manufacture(result.hero, ArtifactPosition::MACH3);
	result.kind = kindOf(result.faction);
	result.supply = newHorizonsEquipment::tentScaling(result.hero);
	result.outputPercent = std::clamp(battle.battleGetActivationOutputPercent(healer), 0, 100);
	return result;
}

bool Plan::legal() const
{
	if(!eligible)
		return false;
	if(kind == Kind::ARCANE_WARD)
		return !cleansedBonuses.empty();
	if(kind == Kind::SHAMAN_TONIC)
		return tonicImproved;
	return totalHealedHP() > 0 || (kind == Kind::WITCH_HUT && !buffs.empty());
}

int restorationPercent(const Context & context, const battle::Unit & patient)
{
	return 100 + newHorizonsEquipment::tentDirectTreatmentPercent(context.hero, context.faction,
		patient.getSurvivingMissingHealth() > 0);
}

std::optional<int64_t> ownTreatmentBudget(const Context & context, const battle::Unit & patient)
{
	int64_t base = 0;
	if(context.kind == Kind::HOSPITALLER)
		base = hospitallerTreatment(context.supply);
	else if(context.kind == Kind::WITCH_HUT)
		base = witchHutTreatment(context.supply);
	else if(context.kind == Kind::SHADOW_APOTHECARY)
		base = shadowApothecaryTreatment(context.supply);
	else if(context.kind == Kind::ELEMENTAL_SANCTUARY)
		base = elementalSanctuaryPrimary(context.supply);
	else
		return std::nullopt;
	return scalePercent(scalePercent(base, restorationPercent(context, patient)), context.outputPercent);
}

std::pair<SpellID, std::vector<Bonus>> arcaneWardCleanse(const CBattleInfoCallback & battle,
	const battle::Unit & patient)
{
	const auto eligibleGroups = newHorizonsPurify::eligibleSpellEffectGroups(battle.getBattle()->getMagicRules(), &patient);
	const auto effects = battle.getBattle()->getLocalSpellEffects(patient.unitId());
	for(const auto spell : battle::spellGroupsOldestFirst(effects))
		if(vstd::contains(eligibleGroups, spell) && newHorizonsPurify::isMagicalSpellEffectGroup(&patient, spell))
			return {spell, newHorizonsPurify::spellEffectGroupBonuses(&patient, spell)};
	return {SpellID::NONE, {}};
}

Plan plan(const Context & context, const battle::Unit & patient)
{
	Plan result;
	result.kind = context.kind;
	result.eligible = eligible(context, patient);
	if(!result.eligible)
		return result;
	if(context.kind == Kind::ARCANE_WARD)
		previewCleanse(context, patient, result);
	else if(context.kind == Kind::SHAMAN_TONIC)
		previewTonic(context, patient, result);
	else
		previewTreatment(context, patient, result);
	if(context.kind == Kind::WITCH_HUT)
		result.buffs = witchHutBuffs(*context.battle, *context.healer, patient,
			static_cast<int>(scalePercent(witchHutSpellPower(context.supply), context.outputPercent)));
	return result;
}
}
