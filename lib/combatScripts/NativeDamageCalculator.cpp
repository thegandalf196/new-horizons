/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NativeDamageCalculator.h"
#include "../battle/CBattleInfoCallback.h"
#include "NativeDamageFacts.h"
#include "NativeDamageFactors.h"
#include "NativeHellfireBatteryDamage.h"
#include "../battle/DamageInteger.h"
#include "../battle/IBattleState.h"
#include "../battle/resistance/ResistanceAttack.h"
#include "../spells/IncomingMagicalDamage.h"

#include <cmath>

namespace nativeDamage
{
namespace
{
double apply(double base, double factor, double cap, bool stabilize = false, int resisted = 0, int vulnerablePercent = 0)
{
	// Resistance removes its share from the whole damage number, in integers,
	// before the minimum of one and the cap on damage received. What a magical
	// attack gains from the target's vulnerability it gains before that.
	if(resisted > 0 || vulnerablePercent > 0)
		return std::min(cap, std::max(1.0, static_cast<double>(resistance::applyToDamage(spells::scaleIncomingMagicalDamage(
			damageInteger::boundedNonnegative(std::floor(base * factor)), vulnerablePercent), resisted))));
	double damage = base * factor;
	if(stabilize)
	{
		const double nearest = std::floor(damage + 0.5);
		const double tolerance = std::max(1e-12, std::abs(damage) * 1e-14);
		if(std::abs(damage - nearest) <= tolerance) damage = nearest;
	}
	return std::min(cap, std::max(1.0, std::floor(damage)));
}

double casualties(const UnitFacts & defender, double damage)
{
	if(defender.phantomIntegrity > 0)
		return damage >= defender.phantomIntegrity ? std::max(0.0, defender.count) : 0;
	if(damage < defender.firstHealth) return 0;
	return std::min(1 + std::floor((damage - defender.firstHealth) / defender.maxHealth), defender.count);
}
}

DamageEstimation calculateAttack(const DamageAttackInfo & info, const Facts & facts,
	const CBattleInfoCallback * callback, int firePermille)
{
	const bool usesStage = hasPhysicalDamageReductionStage(info);
	const bool penetratesLegacy = info.physicalDamage && !usesStage && info.coordinatedPhysicalProtectionIgnorePercent > 0;
	const auto [baseMin, baseMax] = baseDamage(info, facts);
	const auto modifiers = foldDamageModifiers(info, facts, firePermille > 0);
	const auto final = finalDamageFactors(info, facts);
	// A magical attack meets the Magic Resistance its preparation resolved; a
	// physical one the Melee or Ranged Resistance of the payload.
	const int resisted = usesResistance(info) ? info.resistanceUsedBasisPoints
		: !info.physicalDamage && info.resistanceFacts.prepared ? std::max(0, info.resistanceFacts.magicUsedBasisPoints) : 0;
	const bool magical = !info.physicalDamage && info.resistanceFacts.prepared;
	const int vulnerable = magical ? std::max(0, info.resistanceFacts.magicVulnerabilityPercent) : 0;
	const double protection = usesStage && !usesResistance(info) ? physicalDamageReductionFactor(info, facts.physicalProtection) : 1.0;
	double cap = std::numeric_limits<double>::infinity();
	const double capPercent = facts.defender.value(BonusType::DAMAGE_RECEIVED_CAP);
	if(capPercent > 0) cap = std::floor(facts.defender.maxHealth * capPercent / 100);
	double damageFactor = finalDamageFactor(final, modifiers.raising * modifiers.lowering * protection, true);
	damageFactor = applyLegacyPhysicalProtection(info, damageFactor, usesStage, penetratesLegacy, modifiers.legacyProtection);
	const bool stabilize = usesStage && protection < 1;
	const double beforeDefense = modifiers.raising * final.heroOrder * final.preemptive * final.cleave * final.followUp * final.activation
		* final.sylvan * final.specialty * final.luck * final.inspiration;
	if(callback && firePermille > 0)
		return hellfireBattery::calculate(*callback, info, facts, damageFactor, beforeDefense, firePermille,
			commonDamageFactor(final, modifiers), resisted);
	const double low = apply(baseMin, damageFactor, cap, stabilize, resisted, vulnerable);
	const double high = apply(baseMax, damageFactor, cap, stabilize, resisted, vulnerable);
	return DamageEstimation{
		{damageInteger::boundedNonnegative(low), damageInteger::boundedNonnegative(high)},
		{damageInteger::boundedNonnegative(casualties(facts.defender, low)), damageInteger::boundedNonnegative(casualties(facts.defender, high))},
		{damageInteger::boundedNonnegative(apply(baseMin, beforeDefense, cap)), damageInteger::boundedNonnegative(apply(baseMax, beforeDefense, cap))}
	};
}

DamageEstimation calculate(const DamageAttackInfo & info, const Facts & facts)
{
	return calculateAttack(info, facts, nullptr, 0);
}
}

DamageEstimation NativeDamageCalculator::calculate(const CBattleInfoCallback & battle, DamageAttackInfo & info) const
{
	// Resolved here, once per calculation, so that every caller of the calculator
	// (a dealt blow, a preview, the AI) reads the same number.
	if(const auto * state = battle.getBattle())
		info.resistanceUsedBasisPoints = resistance::usedForAttack(info, state->getMagicRules());
	const auto * attacker = battle.preparedUnitDamageFacts(*info.attacker, info.shooting);
	const auto * defender = battle.preparedUnitDamageFacts(*info.defender, info.shooting);
	auto result = nativeDamage::calculateAttack(info, attacker && defender
		? nativeDamage::capturePrepared(battle, info, *attacker, *defender)
		: nativeDamage::capture(battle, info), &battle, nativeDamage::hellfireBattery::firePermille(battle, info));
	// Under the Resistance rules a weakened retaliation is one factor of the
	// calculation above; the number tells later steps not to weaken it again.
	result.resistanceUsedBasisPoints = info.resistanceUsedBasisPoints;
	// A magical attack reports the Magic Resistance it met the same way: its
	// vulnerability and its weakened retaliation were taken above as well.
	if(!info.physicalDamage && info.resistanceFacts.prepared)
		result.resistanceUsedBasisPoints = std::max(0, info.resistanceFacts.magicUsedBasisPoints);
	return result;
}
