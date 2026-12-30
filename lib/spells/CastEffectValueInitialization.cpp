/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsPlacementPower.h"
#include "NewHorizonsDirectDamage.h"
#include "ISpellMechanics.h"
#include "CSpell.h"
#include "ObstacleCasterProxy.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsRestorationPools.h"
#include "NewHorizonsCureHealing.h"
#include "NewHorizonsSorcery.h"
#include "NewHorizonsTimedMagnitudes.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../mapObjects/CGHeroInstance.h"
namespace spells
{
void BaseMechanics::initializeEffectValue(const IBattleCast * event)
{
	const auto value = event->getEffectValue();
	effectValueWasOverridden = value.has_value();
	const auto * reanimateBattle = cb->getBattle();
	const auto * reanimateHero = caster->getHeroCaster();
	if(reanimateBattle && reanimateHero && newHorizonsMagic::reanimateEnabled(
		reanimateBattle->getMagicRules(), owner->getId()))
	{
		// Re-animate historically derives its pool from raw hero Attributes,
		// ignoring generic effect-value overrides. Keep that contract while
		// sharing the same rational pool with its preview and specialty.
		effectValue = *newHorizonsMagic::reanimateBaseHealingPool(
			reanimateBattle->getMagicRules(), reanimateHero, owner->getId(),
			std::max(reanimateHero->getEffectPower(owner), 0),
			getCastSpellPowerComponentBonusPercent(), getSpellPowerCoefficientBasisPoints());
	}
	else if(value.has_value())
		effectValue = *value; // Explicit zero is an override, not absence.
	else if(const auto casterValue = caster->getEffectValue(owner); casterValue != 0)
	{
		effectValue = casterValue; // Legacy numeric caster zero means absence.
		if(const auto * obstacle = dynamic_cast<const ObstacleCasterProxy *>(caster); obstacle && obstacle->sourceObstacle().damageSnapshot)
			effectValueCounted = newHorizonsSpellDamage::storedCounted(obstacle->getCapturedMdrPenetration());
	}
	else
	{
	const auto * battle = cb->getBattle();
	const int spellPowerCoefficientBasisPoints = getSpellPowerCoefficientBasisPoints();
	const auto * heroCaster = caster->getHeroCaster();
	const bool damageSpell = owner->isDamage() || usesNewHorizonsEarthquake();
	const int damagePerkBonusPercent = battle && damageSpell
		? newHorizonsMagic::spellPowerDamagePerkBonusPercent(battle->getMagicRules(), heroCaster, owner)
		: 0;
	// Earthquake takes no specialty of its own.
	const int damageSpecialtyPercent = owner->isDamage() && !usesNewHorizonsEarthquake() && heroCaster
		? heroCaster->getDamageSpellSpecialtyBonusPercent(owner->getId())
		: 0;
		const int empowerBonusPercent = battle
			? newHorizonsMagic::empowerSpellBonusPercent(
				battle->getMagicRules(), caster->getHeroCaster(), owner->getId(), isMassSlow() ? 3 : 1)
			: 0;
		static const JsonNode withoutRules;
		const auto & rules = battle ? battle->getMagicRules() : withoutRules;
		const auto power = damageSpell ? newHorizonsSpellDamage::powerBonuses(rules, getDirectDamageSpellPowerCoefficientBasisPoints(),
			damagePerkBonusPercent, empowerBonusPercent, damageSpecialtyPercent)
			: newHorizonsSpellDamage::PowerBonuses{spellPowerCoefficientBasisPoints, empowerBonusPercent, 0};
		const bool bonusesAdd = damageSpell && newHorizonsSpellDamage::bonusesAdd(rules);
		if(usesNewHorizonsEarthquake())
		{
			const auto & profile = rules["spells"]["core:earthquake"]["earthquake"];
			effectValue = newHorizonsMagic::earthquakeRawDamage(profile, effectPower,
				power.coefficientBasisPoints, power.empowerPercent);
			if(bonusesAdd)
				effectValueCounted = effectValue - newHorizonsMagic::earthquakeRawDamage(profile, effectPower, 10000, 0);
		}
		else if(battle && owner->getJsonKey() == "new-horizons:hydrasVitality"
			&& newHorizonsMagic::rulesActive(battle->getMagicRules())
			&& battle->getMagicRules()["rulesetVersion"].Integer()
				>= newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION)
		{
			// Millionths of one percent preserve fractional School scaling
			// until the effect rounds the resulting creature HP. Capacity uses
			// the canonical raw attribute, not the legacy divisor.
			const auto * hero = caster->getHeroCaster();
			const int specialtyPercent = hero ? hero->getNonDamageSpellSpecialtyBonusPercent(owner->getId()) : 0;
			effectValue = newHorizonsMagic::hydraCapacityMillionths(effectPower, spellPowerCoefficientBasisPoints, getEmpowerSpellBonusPercent(), specialtyPercent);
		}
		else if(battle && newHorizonsMagic::cureEnabled(battle->getMagicRules(), owner->getId()))
		{
			effectValue = newHorizonsMagic::cureHealingBudget(caster->getHeroCaster(), effectPower,
				spellPowerCoefficientBasisPoints, getEmpowerSpellBonusPercent());
		}
		else if(battle && newHorizonsMagic::resurrectionRestorationEnabled(
			battle->getMagicRules(), owner->getId()))
		{
			// Both the fixed pool and the Spell Power-derived pool remain separate:
			// School/Spellcraft, shared cast modifiers and the specialty affect only
			// the raw Spell Power component.
			const auto * hero = caster->getHeroCaster();
			const int specialtyPercent = hero
				? hero->getNonDamageSpellSpecialtyBonusPercent(owner->getId()) : 0;
			effectValue = newHorizonsMagic::resurrectionRestorationPool(effectPower,
				spellPowerCoefficientBasisPoints, getEmpowerSpellBonusPercent(), specialtyPercent);
		}
		else
		{
			std::optional<int64_t> savedValue;
			if(battle)
			{
				if(const auto formula = newHorizonsMagic::spellDirectDamage(
					battle->getMagicRules(), owner->getJsonKey(), heroCaster != nullptr))
				{
					savedValue = formula->evaluateBasisPoints(
						effectPower, getEffectPowerDivisor(), power.coefficientBasisPoints, power.empowerPercent,
						power.specialtyPercent);
					if(bonusesAdd)
						effectValueCounted = *savedValue - formula->evaluateBasisPoints(effectPower, getEffectPowerDivisor());
					if(damagePerkBonusPercent > 0)
						effectValueWithoutPerks = formula->evaluateBasisPoints(effectPower, getEffectPowerDivisor(),
							getDirectDamageSpellPowerCoefficientBasisPoints(), empowerBonusPercent, damageSpecialtyPercent);
				}
			}

			if(savedValue)
				effectValue = *savedValue;
			else if(power.coefficientBasisPoints != 10000
				|| power.empowerPercent > 0 || power.specialtyPercent > 0)
			{
				const int64_t powerNumerator = static_cast<int64_t>(owner->getBasePower()) * effectPower;
				effectValue = owner->getLevelPower(effectLevel)
					+ spells::scaleSpellPowerComponentWithCoefficientBasisPoints(powerNumerator, getEffectPowerDivisor(),
						power.coefficientBasisPoints, power.empowerPercent, power.specialtyPercent);
				if(bonusesAdd)
					effectValueCounted = effectValue - owner->getLevelPower(effectLevel) - powerNumerator / getEffectPowerDivisor();
			}
			else
				effectValue = owner->calculateRawEffectValue(effectLevel, effectPower, 1, getEffectPowerDivisor());
		}
	}
	vstd::amax(effectValue, 0);
}
}
