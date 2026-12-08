/*
 * NewHorizonsFirstAid.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../entities/hero/NewHorizonsQuartermaster.h"
#include "CBattleInfoCallback.h"
#include "IBattleInfoCallback.h"
#include "CUnitState.h"
#include "FirstAidTreatment.h"
#include "HealingReceipt.h"
#include "HealingPreview.h"
#include "NewHorizonsSupportEquipment.h"
#include "NewHorizonsTentRiders.h"
#include "../CStack.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../entities/hero/NewHorizonsHerbalSurgeon.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../mapObjects/CGHeroInstance.h"
#include <limits>
namespace
{
int64_t firstAidHealingBase(const CGHeroInstance * owner)
{
	if(!owner)
		return 0;
	if(const auto siege = owner->getSiegeCapabilities();
		siege && owner->getCapabilityRules()["rulesetVersion"].Integer() >= 3)
		return newHorizonsQuartermaster::hasPerk(owner, newHorizonsQuartermaster::Perk::MedicalSupplies)
			? owner->getCapturedSiegeOutput(newHorizonsQuartermaster::tentSupply(owner), "firstAidHealing")
			: siege->firstAidHealing;
	return owner->valOfBonuses(BonusType::MANUAL_CONTROL,
		BonusSubtypeID(CreatureID(CreatureID::FIRST_AID_TENT)));
}

int64_t scaledFirstAidOutput(int64_t base, int32_t outputPercent)
{
	if(base <= 0 || outputPercent <= 0)
		return 0;
	return (base / 100) * outputPercent + ((base % 100) * outputPercent) / 100;
}
}

int64_t CBattleInfoCallback::battleGetFirstAidHealingOutput(const battle::Unit * healer) const
{
	if(!healer || !healer->isFirstAidTent())
		return 0;
	if(const auto typed = newHorizonsEquipment::typedTentOutput(battleGetOwnerHero(healer),
		battleGetActivationOutputPercent(healer), false))
		return *typed;
	return scaledFirstAidOutput(firstAidHealingBase(battleGetOwnerHero(healer)),
		battleGetActivationOutputPercent(healer));
}

int64_t CBattleInfoCallback::battleGetFirstAidCreatureHealingOutput(
	const battle::Unit * healer, const battle::Unit * target, int treatmentPercent) const
{
	if(!healer || !healer->isFirstAidTent())
		return 0;
	if(!target || !target->alive() || !target->isValidTarget()
		|| target->isTurret() || target->hasBonusOfType(BonusType::SIEGE_WEAPON)
		|| !battleMatchActionController(healer, target, true))
		return battleGetFirstAidHealingOutput(healer);
	const auto * hero = battleGetOwnerHero(healer);
	const int activationPercent = battleGetActivationOutputPercent(healer);
	const auto typed = newHorizonsEquipment::typedTentOutput(hero,
		activationPercent * treatmentPercent / 100, true, target, this);
	int64_t specialtyBudget;
	if(typed)
		specialtyBudget = *typed;
	else
	{
		const auto ordinary = scaledFirstAidOutput(
			scaledFirstAidOutput(firstAidHealingBase(hero), activationPercent), treatmentPercent);
		specialtyBudget = newHorizonsHeroes::tentCreatureHealingBudget(ordinary, hero);
		if(hero && target->getSurvivingMissingHealth() > 0)
			if(const auto specialty = hero->getDruidSpecialtyRules(newHorizonsHeroes::DruidSpecialtyKind::RESTORATIVE_SORCERESS))
				specialtyBudget += newHorizonsHeroes::druidSpecialtyExtra(ordinary,
					newHorizonsHeroes::druidSpecialtyPercent(hero->level, specialty->restorativeSorceress));
	}
	if(newHorizonsEquipment::usesSharedTentTreatment(hero))
	{
		const int embalmer = newHorizonsEquipment::manufacture(hero, ArtifactPosition::MACH3) == FactionID::NECROPOLIS
			&& target->hasBonusOfType(BonusType::UNDEAD) ? 25 : 0;
		return newHorizonsEquipment::tentPoolWithCasualtyBonus(specialtyBudget,
			target->getSurvivingMissingHealth(), embalmer);
	}
	return specialtyBudget;
}
int64_t CBattleInfoCallback::battleGetBattlefieldMedicRestorationBudget(
	const battle::Unit * healer, const battle::Unit * target) const
{
	(void)healer;
	(void)target;
	return 0; // Battlefield Medic, the only casualty restoration of the legacy Tent, is retired.
}

FirstAidHealingPreview CBattleInfoCallback::battleGetFirstAidHealingPreview(
	const battle::Unit * healer, const battle::Unit * target, int treatmentPercent) const
{
	FirstAidHealingPreview result;
	if(!getBattle() || !healer || !healer->isFirstAidTent() || !healer->alive()
		|| !target || !target->alive() || !target->isValidTarget()
		|| (target->hasBonusOfType(BonusType::SIEGE_WEAPON) && !battleCanRepairWarMachine(healer, target))
		|| !battleMatchActionController(healer, target, true))
		return result;

	if(battleCanRepairWarMachine(healer, target))
	{
		auto changed = target->acquireState();
		auto repair = battleGetFirstAidHealingOutput(healer);
		result.survivorHealedHP = changed->heal(repair, EHealLevel::HEAL, EHealPower::PERMANENT).healedHealthPoints;
		return result;
	}
	if(newHorizonsEquipment::usesSharedTentTreatment(battleGetOwnerHero(healer)))
	{
		if(!newHorizonsEquipment::eligibleTentPatient(*this, healer, target))
			return result;
		const auto cleanse = newHorizonsEquipment::tentIntrinsicCleanse(*this, healer, target);
		int64_t survivingWounds = 0;
		const auto healed = battle::previewHealingAfterRemoval(*target, cleanse.removed,
			[&](const battle::Unit & cleansed)
			{
				survivingWounds = cleansed.getSurvivingMissingHealth();
				return battleGetFirstAidCreatureHealingOutput(healer, &cleansed, treatmentPercent);
			}, battle::livingPermanentHealingLevel(*target), EHealPower::PERMANENT);
		result.survivorHealedHP = std::min(healed.healedHealthPoints, survivingWounds);
		result.restoredHP = healed.healedHealthPoints - result.survivorHealedHP;
		result.restoredCount = healed.resurrectedCount;
		result.intrinsicCleanse = !cleanse.empty();
		result.usefulRider = newHorizonsEquipment::tentRiderUseful(*this, healer, target);
		return result;
	}
	auto state = target->acquireState();
	auto healing = battleGetFirstAidCreatureHealingOutput(healer, target);
	result.survivorHealedHP = state->heal(healing, EHealLevel::HEAL,
		EHealPower::PERMANENT).healedHealthPoints;
	auto restoration = battleGetBattlefieldMedicRestorationBudget(healer, target);
	const auto restored = state->heal(restoration, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	result.restoredHP = restored.healedHealthPoints;
	result.restoredCount = restored.resurrectedCount;
	return result;
}

bool CBattleInfoCallback::battleCanHealWithFirstAidTent(
	const battle::Unit * healer, const battle::Unit * target) const
{
	if(!healer || !healer->isFirstAidTent() || !target
		|| !battleMatchActionController(healer, target, true))
		return false;

	if(battleCanRepairWarMachine(healer, target))
		return true;

	if(newHorizonsEquipment::usesSharedTentTreatment(battleGetOwnerHero(healer)))
	{
		const auto preview = battleGetFirstAidHealingPreview(healer, target);
		return preview.totalHealedHP() > 0 || preview.intrinsicCleanse || preview.usefulRider;
	}

	// Preserve ordinary Tent admission; only Medic introduces casualty-only recipients.
	const auto * stack = dynamic_cast<const CStack *>(target);
	if(stack && stack->canBeHealed())
		return true;
	return battleGetBattlefieldMedicRestorationBudget(healer, target) > 0
		&& battleGetFirstAidHealingPreview(healer, target).restoredHP > 0;
}
const battle::Unit * CBattleInfoCallback::battleGetFirstAidTriageTarget(
	const battle::Unit * healer, const battle::Unit * primary) const
{
	(void)healer;
	(void)primary;
	return nullptr; // Triage is retired (owner decision 2026-12-08).
}
int64_t CBattleInfoCallback::getFirstAidHealValue(const CGHeroInstance * owner, const battle::Unit * target) const
{
	RETURN_IF_NOT_BATTLE(0);
	if(!owner || !target)
		return 0;

	int64_t base = firstAidHealingBase(owner);
	if(const auto * activeHealer = battleActiveUnit(); activeHealer && activeHealer->isFirstAidTent()
		&& battleGetOwnerHero(activeHealer) == owner)
	{
		if(newHorizonsEquipment::usesSharedTentTreatment(owner))
			return battleGetFirstAidHealingPreview(activeHealer, target).totalHealedHP();
		base = battleGetFirstAidCreatureHealingOutput(activeHealer, target);
	}

	if(base <= 0)
		return 0;

	auto state = target->acquireState();

	return state->heal(base, EHealLevel::HEAL, EHealPower::PERMANENT).healedHealthPoints;
}
