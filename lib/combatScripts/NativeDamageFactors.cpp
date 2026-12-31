/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NativeDamageFactors.h"
#include "NativeDamageFacts.h"
#include "IDamageCalculatorScript.h"
#include "NativePhysicalProtection.h"
#include "../battle/resistance/ResistanceSources.h"

#include <cmath>
#include <stdexcept>

namespace nativeDamage
{
namespace
{
enum class FactorIndex : size_t
{
	AttackDefense = 0,
	LegacyPhysicalFirst = 8,
	LegacyPhysicalLast = 12,
	Petrification = 18
};
bool legacyPhysicalFactor(size_t index)
{
	return index >= static_cast<size_t>(FactorIndex::LegacyPhysicalFirst)
		&& index <= static_cast<size_t>(FactorIndex::LegacyPhysicalLast);
}
bool physicalOnlyFactor(size_t index)
{
	return index == static_cast<size_t>(FactorIndex::AttackDefense)
		|| legacyPhysicalFactor(index) || index == static_cast<size_t>(FactorIndex::Petrification);
}
double nonnegativePercent(double value) { return std::max(0.0, value / 100); }
double multiplyPercents(const std::vector<int> & values)
{
	double result = 1.0;
	for(const auto value : values)
		result *= nonnegativePercent(value);
	return result;
}

double defenseIgnored(const DamageAttackInfo & info, double reduction, double defense, bool targetDefense)
{
	reduction /= 100;
	if(targetDefense && info.warMachinesRunicBoltsPart == 2)
		return std::max(0.0, defense);
	double ignored = reduction > 0 ? std::floor(reduction * defense) + 1 : 0;
	if(targetDefense && info.shooting && info.luckyStrike)
		ignored += std::floor(static_cast<double>(info.luckyRangedDefenseIgnorePercent) * defense / 100);
	if(targetDefense && info.shooting && info.physicalDamage)
	{
		ignored += std::floor(static_cast<double>(info.rangedDefenseIgnoreBasisPoints) * std::max(0.0, defense) / 10000);
		ignored += std::floor(static_cast<double>(info.archeryRangedDefenseIgnorePercent) * std::max(0.0, defense) / 100);
		ignored += std::floor(static_cast<double>(info.warMachinesPiercingBoltsDefenseIgnorePercent) * std::max(0.0, defense) / 100);
	}
	if(targetDefense && !info.shooting && info.physicalDamage && info.coordinatedMeleeDefenseIgnorePercent > 0)
		ignored += std::floor(static_cast<double>(info.coordinatedMeleeDefenseIgnorePercent) * std::max(0.0, defense) / 100);
	if(targetDefense && !info.shooting && info.physicalDamage && info.stormWingsDefenseIgnorePercent > 0)
		ignored += std::floor(static_cast<double>(info.stormWingsDefenseIgnorePercent) * std::max(0.0, defense) / 100);
	if(targetDefense && !info.shooting)
	{
		ignored += std::floor(static_cast<double>(info.chargeDefenseIgnorePercent) * defense / 100);
		ignored += std::floor(static_cast<double>(info.meleeDefenseIgnorePercent) * defense / 100);
	}
	if(targetDefense)
		ignored += std::floor(static_cast<double>(info.arcaneInspirationDefenseIgnorePercent) * std::max(0.0, defense) / 100);
	if(targetDefense && info.physicalDamage && info.equipmentDefenseIgnoreBasisPoints > 0)
	{
		const double remaining = std::max(0.0, defense - ignored);
		ignored += std::floor(remaining * std::clamp(info.equipmentDefenseIgnoreBasisPoints, 0, 10000) / 10000);
	}
	return -std::min(ignored, defense);
}

double attackDefenseFactor(const DamageAttackInfo & info, const Facts & facts)
{
	const auto & attacker = facts.attacker;
	const auto & defender = facts.defender;
	double frenzy = attacker.value(BonusType::IN_FRENZY);
	if(frenzy != 0)
		frenzy = std::trunc(frenzy * (attacker.defense
			+ defenseIgnored(info, facts.defenderDefenseReduction, attacker.defense, false)) / 100);
	const double slayer = defender.has(BonusType::KING) && facts.hasSlayer
		&& facts.slayerMastery >= defender.value(BonusType::KING) ? facts.slayerValue : 0;
	double ignoredAttack = 0;
	if(defender.has(BonusType::ENEMY_ATTACK_REDUCTION) && facts.defenderAttackReduction > 0)
		ignoredAttack = std::max(0.0, std::floor(attacker.attack * (100 - facts.defenderAttackReduction) / 100))
			- attacker.attack;
	const double attack = attacker.attack + frenzy + slayer + ignoredAttack;
	double defense = 0;
	// A Magic Shot is struck against the captured reference Defense: the
	// target's Defense, its stance and everything that ignores Defense are not read.
	if(info.resistanceFacts.magicShot)
		defense = info.resistanceFacts.magicShotReferenceDefense;
	else if(!defender.has(BonusType::IN_FRENZY))
	{
		defense = defender.defense;
		// The Resistance rules turn the doubled Defend of Battlefield Mastery into Defense.
		if(info.resistanceFacts.masteryDefense > 0 && usesResistance(info))
			defense += info.resistanceFacts.masteryDefense;
		if(!info.shooting)
		{
			const double ignoredStance = std::floor(static_cast<double>(info.defensiveStanceDefenseBonus)
				* std::max(0, std::min(100, info.defensiveStanceDamageReductionIgnorePercent)) / 100);
			defense = std::max(0.0, defense - ignoredStance);
		}
		defense += defenseIgnored(info, facts.attackerDefenseReduction, defense, true);
	}
	const double advantage = attack - defense;
	if(advantage > 0) return std::min(info.attackFactorPerPoint * advantage, info.attackFactorCap);
	if(advantage < 0) return -std::min(info.defenseFactorPerPoint * -advantage, info.defenseFactorCap);
	return 0;
}

}

double rangeFactor(const DamageAttackInfo & info, const Facts & facts)
{
	if(info.shooting)
	{
		if(info.archeryAdjacentRangedTarget)
		{
			if(info.archeryIgnoreAdjacentRangedPenalty)
			{
				if(info.pointBlankPreservesAdjacentExemption) return 0;
				return info.targetedRangedCommand ? -0.25 : 0;
			}
			return info.targetedRangedCommand ? -0.25 : -0.5;
		}
		if(facts.distancePenalty)
			return info.targetedRangedCommand || info.archeryHighArc ? -0.25 : -0.5;
		return 0;
	}
	// A shooter in melee strikes with its Melee Attack; there is no fixed penalty.
	return 0;
}

double wallFactor(const DamageAttackInfo & info, const Facts & facts)
{
	return (info.shooting && !info.archeryIgnoreObstaclePenalty && !info.archeryHighArc && facts.wallPenalty)
		? (info.targetedRangedCommand ? -0.25 : -0.5) : 0.0;
}

bool rangedPenaltyApplies(const DamageAttackInfo & info, const Facts & facts)
{
	return rangeFactor(info, facts) < 0 || wallFactor(info, facts) < 0;
}

std::pair<double, double> baseDamage(const DamageAttackInfo & info, const Facts & facts)
{
	if(info.sampledBaseDamage < -1)
		throw std::invalid_argument("Sampled attacker base must be nonnegative or absent");
	if(info.sampledBaseDamage >= 0)
	{
		const double damage = static_cast<double>(info.sampledBaseDamage)
			+ (info.machineBaseDamage > 0 ? std::max(0.0, info.machineEquipmentDamage) : 0.0);
		return {damage, damage};
	}
	const auto & attacker = facts.attacker;
	double low = attacker.minDamage;
	double high = attacker.maxDamage;
	if(low > high)
	{
		std::ostringstream error;
		error << "creature " << attacker.creatureKey << " has minimal damage (" << low
			<< ") greater than maximal damage (" << high << ")";
		throw std::runtime_error(error.str());
	}
	if(attacker.has(BonusType::SIEGE_WEAPON) && !attacker.turret && info.machineBaseDamage <= 0)
	{
		const double multiplier = info.siegeSkillMultiplier > 0 ? info.siegeSkillMultiplier
			: facts.heroArtifactAttack + facts.heroBaseAttack + 1;
		low *= multiplier;
		high *= multiplier;
	}
	const double shift = attacker.value(BonusType::ALWAYS_MAXIMUM_DAMAGE) - attacker.value(BonusType::ALWAYS_MINIMUM_DAMAGE);
	low = std::max(1.0, low + shift);
	high = std::max(1.0, high + shift);
	const bool cursed = attacker.has(BonusType::ALWAYS_MINIMUM_DAMAGE);
	const bool blessed = attacker.has(BonusType::ALWAYS_MAXIMUM_DAMAGE);
	if(!(cursed && blessed))
	{
		if(info.archeryMaximumCreatureDamage) low = high;
		else if(cursed) high = low;
		else if(blessed) low = high;
	}
	low *= attacker.count;
	high *= attacker.count;
	if(!attacker.has(BonusType::SIEGE_WEAPON) && info.leadershipEfficiency > 0.0 && info.leadershipEfficiency < 1.0)
	{
		low *= info.leadershipEfficiency;
		high *= info.leadershipEfficiency;
	}
	if(attacker.has(BonusType::SIEGE_WEAPON) && info.machineBaseDamage > 0)
		low = high = info.machineBaseDamage + std::max(0.0, info.machineEquipmentDamage);
	return {low, high};
}

/// A magical attack prepared under the Resistance rules: a magical creature's
/// shot or blow, a Magic Shot.
static bool meetsMagicResistanceAlone(const DamageAttackInfo & info)
{
	return !info.physicalDamage && info.resistanceFacts.prepared;
}

std::array<double, 25> factors(const DamageAttackInfo & info, const Facts & facts)
{
	const auto & attacker = facts.attacker;
	const auto & defender = facts.defender;
	std::array<double, 25> result{};
	result[0] = attackDefenseFactor(info, facts);
	result[1] = (facts.damageBoost + (info.shooting ? info.targetedRangedCommandPercent : 0)
		+ info.executionerDamagePercent + info.heroOrderDamagePercent
		+ info.bloodrageDamagePercent + info.elementalAttunementDamagePercent + info.shroudFlankingDamagePercent + info.shroudDeepFlankDamagePercent
		+ info.newHorizonsArcheryDamagePercent + info.battlecraftWaitDamagePercent
		+ info.relentlessAssaultDamagePercent + info.archeryCrossfireDamagePercent) / 100;
	result[2] = attacker.value(BonusType::GENERAL_DAMAGE_PREMY) / 100
		+ attacker.value(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE) / 1000;
	if(info.luckyStrike && !info.newHorizonsFinalLuck && info.sylvanLuckyStrikeTotalPercent <= 0)
		result[3] = 1.0 + attacker.value(BonusType::LUCKY_STRIKE_DAMAGE_PERCENTAGE) / 100;
	if(info.chargeDistance > 0 && attacker.has(BonusType::JOUSTING) && !defender.has(BonusType::CHARGE_IMMUNITY))
		result[4] = info.chargeDistance * attacker.value(BonusType::JOUSTING) / 100;
	result[5] = info.deathBlow ? 1.0 : 0;
	result[6] = info.doubleDamage ? facts.doubleDamageBonus / 100 : 0;
	result[7] = attacker.has(BonusType::HATE) ? facts.hatedCreature / 100 : 0;
	const auto protections = legacyPhysicalProtectionFactors(info, facts.physicalProtection);
	// Under the Resistance rules a magical attack meets Magic Resistance alone:
	// no protection of the physical class lowers it.
	if(!meetsMagicResistanceAlone(info))
		std::copy(protections.begin(), protections.end(), result.begin() + 8);
	result[13] = rangeFactor(info, facts);
	const double wall = wallFactor(info, facts);
	// Distance and wall penalties never stack to a quarter: half is the floor.
	if(result[13] < 0 && wall < 0)
		result[13] = std::min(result[13], wall);
	result[14] = (facts.wallPenalty && result[13] >= 0) ? wall : 0.0;
	result[15] = -facts.attackerAttackReduction / 100;
	result[16] = info.unluckyStrike ? -0.5 : 0;
	if(info.shooting && attacker.has(BonusType::FORGETFULL))
		result[17] = -std::min(attacker.value(BonusType::FORGETFULL), 100.0) / 100;
	// Under the Resistance rules a statue's protection is a Resistance source.
	result[18] = defender.has(BonusType::GENERAL_DAMAGE_REDUCTION) && !usesResistance(info) && !meetsMagicResistanceAlone(info)
		? -facts.petrification / 100 : 0;
	// Only Magic Shot checks for the Orb here. Keep the Magic Elemental's own rule.
	if(defender.value(BonusType::LEVEL_SPELL_IMMUNITY) >= 5
		&& (info.resistanceFacts.magicShot ? !info.resistanceFacts.magicShotImmunityNegated
			: attacker.creatureKey == "core:magicElemental"))
		result[19] = -0.5;
	if(defender.has(BonusType::MIND_IMMUNITY) && attacker.creatureKey == "core:psychicElemental")
		result[20] = -0.5;
	if(defender.value(BonusType::VULNERABLE_FROM_BACK) != 0 && facts.toReverse)
		result[21] = defender.value(BonusType::VULNERABLE_FROM_BACK) / 100;
	result[22] = attacker.has(BonusType::HATES_TRAIT) ? facts.hatedTraits / 100 : 0;
	if(attacker.has(BonusType::HATES_FACTION))
		result[22] += facts.hatedFaction / 100;
	if(attacker.has(BonusType::HATES_LEVEL))
		result[22] += facts.hatedLevel / 100;
	result[22] += facts.hatedDepleted / 100 + facts.heroSpells / 100 + info.enchantedDamagePercent / 100.0;
	if(attacker.has(BonusType::REVENGE))
		result[23] = std::sqrt((attacker.baseAmount + 1) * attacker.maxHealth
			/ (attacker.availableHealth + attacker.maxHealth) - 1);
	result[24] = facts.fortification / 100;
	return result;
}
DamageModifierTotals foldDamageModifiers(const DamageAttackInfo & info, const Facts & facts, bool includeCommon)
{
	DamageModifierTotals result;
	const bool penetratesLegacy = info.physicalDamage && !hasPhysicalDamageReductionStage(info)
		&& info.coordinatedPhysicalProtectionIgnorePercent > 0;
	const auto modifiers = factors(info, facts);
	for(size_t index = 0; index < modifiers.size(); ++index)
	{
		const double value = modifiers[index];
		if(value > 0)
		{
			result.raising += value;
		}
		else if(value < 0)
		{
			const double remaining = 1 + std::max(-1.0, value);
			if(penetratesLegacy && legacyPhysicalFactor(index)) result.legacyProtection *= remaining;
			else result.lowering *= remaining;
		}
	}
	if(includeCommon)
		for(size_t index = 0; index < modifiers.size(); ++index)
		{
			if(physicalOnlyFactor(index)) continue;
			if(modifiers[index] > 0) result.commonRaising += modifiers[index];
			else if(modifiers[index] < 0) result.commonLowering *= 1 + std::max(-1.0, modifiers[index]);
		}

	return result;
}

/// Under the Resistance rules every protection that was a multiplier of its own
/// (ranged cover, Crisis Command, Bastion, a Phantom's physical
/// quarter) is a Resistance source inside the cap, so none multiplies here. What
/// makes a target take more (a Phantom against magic, Shatter) stays. A weakened
/// retaliation is a modifier of the attacker's output with a factor of its own.
static void applyResistanceRulesToFinalFactors(const DamageAttackInfo & info, FinalDamageFactors & result)
{
	result.sylvanDefense = 1.0;
	result.bastion = 1.0;
	result.phantom = 1.0;
	result.weakenedRetaliation = (10000.0 - resistance::weakenedRetaliationBasisPoints(info)) / 10000;
}

/// A prepared physical attack that meets no Melee or Ranged Resistance (it names
/// the Magic kind) is protected the older way. Preparation kept Hardened and
/// Startle out of the attacker's multipliers for the Resistance rules, so they
/// return here as the multipliers they were: neither lost nor applied twice.
static void applyPreparedProtectionWithoutResistance(const DamageAttackInfo & info, FinalDamageFactors & result)
{
	const auto & prepared = info.resistanceFacts;
	if(prepared.hardenedPermille > 0)
		result.specialty *= std::max(0.0, 1.0 - prepared.hardenedPermille / 1000.0);
	if(prepared.startled)
		result.sylvan *= resistance::STARTLE_OLDER_RETALIATION_PERCENT / 100.0;
}

FinalDamageFactors finalDamageFactors(const DamageAttackInfo & info, const Facts & facts)
{
	FinalDamageFactors result;
	result.heroOrder = info.heroOrderFinalDamageMultipliers.empty()
		? nonnegativePercent(info.heroOrderFinalDamageMultiplier) : multiplyPercents(info.heroOrderFinalDamageMultipliers);
	result.preemptive = nonnegativePercent(info.preemptiveDamageMultiplier);
	result.cleave = nonnegativePercent(info.cleaveFinalDamageMultiplier);
	result.archery = nonnegativePercent(info.archeryRangedDamageMultiplierPercent);
	result.followUp = nonnegativePercent(info.rangedFollowUpDamagePercent);
	result.activation = nonnegativePercent(info.activationOutputPercent);
	result.sylvan = multiplyPercents(info.sylvanAttackMultipliers);
	result.sylvanDefense = multiplyPercents(info.sylvanDefenseMultipliers)
		* nonnegativePercent(info.commandBeneficiaryDamageMultiplierPercent);
	result.specialty = static_cast<double>(info.ordinaryCreatureSpecialtyDamagePercent) / 100
		* std::max(0.0, info.rampartSpecialtyDamageMultiplier);
	if(info.newHorizonsFinalLuck && info.luckyStrike)
		result.luck = 2.0 + facts.attacker.value(BonusType::LUCKY_STRIKE_DAMAGE_PERCENTAGE) / 100;
	if(info.luckyStrike && info.sylvanLuckyStrikeTotalPercent > 0)
		result.luck = static_cast<double>(info.sylvanLuckyStrikeTotalPercent) / 100;
	result.phantom = facts.defender.phantomIntegrity > 0 ? (info.physicalDamage ? 0.25 : 2.0) : 1.0;
	result.bastion = nonnegativePercent(info.armorerBastionFinalDamageMultiplier);
	result.counterBattery = nonnegativePercent(info.counterBatteryFinalDamageMultiplier)
		* nonnegativePercent(info.warMachinesSpellMarkedQuarryPercent)
		* (info.warMachinesRunicBoltsPart != 0 ? 0.5 : 1.0);
	result.shatter = static_cast<double>(info.frozenShatterFinalDamageMultiplier) / 100;
	result.inspiration = (100.0 + info.arcaneInspirationDamageBonusPercent) / 100
		* (100.0 - info.spellshockOutputPenaltyPercent) / 100;
	if(usesResistance(info))
		applyResistanceRulesToFinalFactors(info, result);
	else if(meetsMagicResistanceAlone(info))
	{
		// Ranged cover, Crisis Command and Bastion are protections of the
		// physical class. A Phantom still takes double from magic.
		result.sylvanDefense = 1.0;
		result.bastion = 1.0;
		result.weakenedRetaliation = (10000.0 - resistance::weakenedRetaliationBasisPoints(info)) / 10000;
	}
	else if(info.physicalDamage && info.resistanceFacts.prepared)
		applyPreparedProtectionWithoutResistance(info, result);
	return result;
}

double finalDamageFactor(const FinalDamageFactors & final, double baseFactor, bool physicalDefenses)
{
	double damage = baseFactor * final.inspiration
		* final.heroOrder * final.preemptive * final.cleave * final.archery * final.followUp
		* final.activation * final.sylvan * final.sylvanDefense;
	if(physicalDefenses)
		damage = damage * final.phantom * final.bastion;
	damage *= final.counterBattery * final.weakenedRetaliation;
	if(physicalDefenses)
		damage *= final.shatter;
	return damage * final.specialty * final.luck;
}

double commonDamageFactor(const FinalDamageFactors & final, const DamageModifierTotals & modifiers)
{
	return finalDamageFactor(final, modifiers.commonRaising * modifiers.commonLowering, false);
}
}
