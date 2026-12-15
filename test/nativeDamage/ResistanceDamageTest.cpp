/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../../lib/battle/resistance/ResistanceAttack.h"
#include "../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../lib/combatScripts/NativeDamageFacts.h"
#include "../../lib/json/JsonNode.h"

// Data-free: the calculator's Resistance step on hand-built facts, so that it
// runs where no game data is installed. The payload carries the resolved
// Resistance the way a battle under the Resistance rules fills it.

namespace
{
nativeDamage::Facts resistanceDamageFacts(double damage, double count, double health)
{
	nativeDamage::Facts result;
	result.attacker.minDamage = result.attacker.maxDamage = damage;
	result.attacker.count = count;
	result.defender.count = 1000;
	result.defender.maxHealth = result.defender.firstHealth = health;
	return result;
}

DamageAttackInfo resistanceDamageBlow(int usedBasisPoints)
{
	DamageAttackInfo result;
	result.physicalDamage = true;
	result.damageKind = battle::DamageKind::MELEE;
	result.resistanceUsedBasisPoints = usedBasisPoints;
	return result;
}
}

TEST(ResistanceDamage, TheShareIsRemovedInWholeNumbers)
{
	const auto facts = resistanceDamageFacts(1, 100, 10);
	EXPECT_EQ(nativeDamage::calculate(resistanceDamageBlow(-1), facts).damage.min, 100);
	EXPECT_EQ(nativeDamage::calculate(resistanceDamageBlow(0), facts).damage.min, 100);
	// 100 * 0.57 is 56.99... in binary floating point; the integer path keeps 57.
	const auto result = nativeDamage::calculate(resistanceDamageBlow(4300), facts);
	EXPECT_EQ(result.damage.min, 57);
	EXPECT_EQ(result.damage.max, 57);
	EXPECT_EQ(result.kills.min, 5);
	EXPECT_EQ(result.damageBeforeDefense.min, 100);
	EXPECT_EQ(nativeDamage::calculate(resistanceDamageBlow(5000), resistanceDamageFacts(1, 101, 10)).damage.min, 50);
}

TEST(ResistanceDamage, TheMinimumOfOneAndTheCapOnDamageReceivedComeAfterIt)
{
	EXPECT_EQ(nativeDamage::calculate(resistanceDamageBlow(5000), resistanceDamageFacts(1, 1, 10)).damage.min, 1);
	auto capped = resistanceDamageFacts(1, 1000, 100);
	capped.defender.values[static_cast<size_t>(BonusType::DAMAGE_RECEIVED_CAP)] = 30;
	EXPECT_EQ(nativeDamage::calculate(resistanceDamageBlow(5000), capped).damage.min, 30);
	capped.defender.values[static_cast<size_t>(BonusType::DAMAGE_RECEIVED_CAP)] = 600;
	EXPECT_EQ(nativeDamage::calculate(resistanceDamageBlow(5000), capped).damage.min, 500);
}

TEST(ResistanceDamage, AMagicalAttackMeetsTheMagicResistanceItsPreparationResolved)
{
	DamageAttackInfo shot;
	shot.physicalDamage = false;
	shot.shooting = true;
	const auto facts = resistanceDamageFacts(1, 100, 10);
	const auto open = nativeDamage::calculate(shot, facts).damage.min;
	ASSERT_GT(open, 10);
	shot.resistanceFacts.prepared = true;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, open) << "nothing was resolved for it";
	shot.resistanceFacts.magicUsedBasisPoints = 5000;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, resistance::applyToDamage(open, 5000));
	// Not the Melee or Ranged number of the payload, and never without the rules.
	shot.resistanceUsedBasisPoints = 2000;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, resistance::applyToDamage(open, 5000));
	shot.resistanceFacts.prepared = false;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, open);
	// A physical blow never reads it.
	auto blow = resistanceDamageBlow(2000);
	const auto physical = nativeDamage::calculate(blow, facts).damage.min;
	blow.resistanceFacts.prepared = true;
	blow.resistanceFacts.magicUsedBasisPoints = 5000;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, physical);
}

TEST(ResistanceDamage, AMagicShotIsStruckAgainstTheReferenceDefenseWhateverTheTargetHas)
{
	DamageAttackInfo shot;
	shot.physicalDamage = false;
	shot.shooting = true;
	shot.attackFactorPerPoint = 0.05;
	shot.attackFactorCap = 3;
	shot.defenseFactorPerPoint = 0.025;
	shot.defenseFactorCap = 0.7;
	const auto against = [&shot](double attack, double defense, double immunity = 0)
	{
		auto facts = resistanceDamageFacts(1, 1000, 10);
		facts.attacker.attack = attack;
		facts.defender.defense = defense;
		facts.defender.values[static_cast<size_t>(BonusType::LEVEL_SPELL_IMMUNITY)] = immunity;
		return nativeDamage::calculate(shot, facts).damage.min;
	};
	// An ordinary magical shot still contests the target's Defense.
	ASSERT_GT(against(12, 2), against(12, 12));
	ASSERT_GT(against(12, 12), against(12, 30));
	shot.resistanceFacts.prepared = true;
	shot.resistanceFacts.magicShot = true;
	shot.resistanceFacts.magicShotReferenceDefense = 12;
	EXPECT_EQ(against(12, 2), 1000);
	EXPECT_EQ(against(12, 12), 1000);
	EXPECT_EQ(against(12, 30), 1000);
	// Attack still counts: 5 percent a point above the reference, 2.5 below.
	EXPECT_EQ(against(15, 30), 1150);
	EXPECT_EQ(against(8, 0), 900);
	// A target immune to all magic takes half; a lower immunity changes nothing.
	EXPECT_EQ(against(12, 30, 5), 500);
	EXPECT_EQ(against(12, 30, 4), 1000);
	// Magic Resistance is taken from the result, once.
	shot.resistanceFacts.magicUsedBasisPoints = 2500;
	EXPECT_EQ(against(15, 30), resistance::applyToDamage(1150, 2500));
}

TEST(ResistanceDamage, BattleWideNegationLiftsOnlyTheMagicShotImmunityHalf)
{
	DamageAttackInfo shot;
	shot.physicalDamage = false;
	shot.shooting = true;
	shot.resistanceFacts.prepared = true;
	shot.resistanceFacts.magicShot = true;
	shot.resistanceFacts.magicShotReferenceDefense = 12;
	auto facts = resistanceDamageFacts(1, 1000, 10);
	facts.attacker.attack = 12;
	facts.defender.values[static_cast<size_t>(BonusType::LEVEL_SPELL_IMMUNITY)] = 5;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 500);
	shot.resistanceFacts.magicShotImmunityNegated = true;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 1000);
	shot.resistanceFacts.magicShot = false;
	facts.defender.defense = 12;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 1000);
	shot.shooting = false;
	facts.attacker.creatureKey = "core:magicElemental";
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 500);
	shot.resistanceFacts.magicShotImmunityNegated = false;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 500);
}

TEST(ResistanceDamage, AMagicalAttackMeetsMagicResistanceAloneAndNoProtectionOfThePhysicalClass)
{
	DamageAttackInfo shot;
	shot.physicalDamage = false;
	shot.shooting = true;
	auto facts = resistanceDamageFacts(1, 1000, 10);
	const auto open = nativeDamage::calculate(shot, facts).damage.min;
	ASSERT_EQ(open, 1000);
	// Each protection alone, the older way and under the Resistance rules.
	const auto expectUntouched = [&](const std::string & name, DamageAttackInfo protectedShot, const nativeDamage::Facts & protectedFacts)
	{
		EXPECT_LT(nativeDamage::calculate(protectedShot, protectedFacts).damage.min, open) << name << " lowers it without the rules";
		protectedShot.resistanceFacts.prepared = true;
		EXPECT_EQ(nativeDamage::calculate(protectedShot, protectedFacts).damage.min, open) << name;
		protectedShot.resistanceFacts.magicUsedBasisPoints = 5000;
		EXPECT_EQ(nativeDamage::calculate(protectedShot, protectedFacts).damage.min, 500) << name << ": 50 is lost, not more";
		EXPECT_EQ(nativeDamage::calculate(protectedShot, protectedFacts).damage.max, 500) << name;
	};
	auto petrified = facts;
	petrified.defender.bonuses.set(static_cast<size_t>(BonusType::GENERAL_DAMAGE_REDUCTION));
	petrified.petrification = 50;
	expectUntouched("a statue", shot, petrified);
	auto order = shot;
	order.heroOrderDamageReductionPercent = 20;
	expectUntouched("the rider of an Order", order, facts);
	auto armorer = shot;
	armorer.newHorizonsArmorerReductionPercent = 15;
	expectUntouched("Armorer", armorer, facts);
	auto cover = shot;
	cover.sylvanDefenseMultipliers = {75};
	expectUntouched("ranged cover", cover, facts);
	auto command = shot;
	command.commandBeneficiaryDamageMultiplierPercent = 80;
	expectUntouched("Crisis Command", command, facts);
	auto immovable = shot;
	immovable.bulwarkImmovableFinalDamageMultiplier = 50;
	expectUntouched("Immovable", immovable, facts);
	auto bastion = shot;
	bastion.armorerBastionFinalDamageMultiplier = 50;
	expectUntouched("Bastion", bastion, facts);
}

TEST(ResistanceDamage, AMagicalAttackOrdersVulnerabilityResistanceTheMinimumAndTheCap)
{
	DamageAttackInfo shot;
	shot.physicalDamage = false;
	shot.shooting = true;
	shot.resistanceFacts.prepared = true;
	const auto facts = resistanceDamageFacts(1, 101, 10);
	ASSERT_EQ(nativeDamage::calculate(shot, facts).damage.min, 101);
	// 101 raised by half is 151; half of that is 75. The other order gives 76.
	shot.resistanceFacts.magicVulnerabilityPercent = 50;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 151);
	shot.resistanceFacts.magicUsedBasisPoints = 5000;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 75);
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.max, 75);
	EXPECT_EQ(nativeDamage::calculate(shot, facts).kills.min, 7);
	// The minimum of one comes after the Resistance.
	shot.resistanceFacts.magicVulnerabilityPercent = 0;
	EXPECT_EQ(nativeDamage::calculate(shot, resistanceDamageFacts(1, 1, 10)).damage.min, 1);
	// And the cap on damage received after both.
	auto capped = resistanceDamageFacts(1, 1000, 100);
	capped.defender.values[static_cast<size_t>(BonusType::DAMAGE_RECEIVED_CAP)] = 30;
	shot.resistanceFacts.magicVulnerabilityPercent = 100;
	EXPECT_EQ(nativeDamage::calculate(shot, capped).damage.min, 30);
	capped.defender.values[static_cast<size_t>(BonusType::DAMAGE_RECEIVED_CAP)] = 2000;
	EXPECT_EQ(nativeDamage::calculate(shot, capped).damage.min, 1000);
	// Without the rules nothing of the preparation is read.
	shot.resistanceFacts.prepared = false;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 101);
}

TEST(ResistanceDamage, APhantomTakesDoubleFromAMagicalAttackUnderTheRulesToo)
{
	DamageAttackInfo shot;
	shot.physicalDamage = false;
	shot.shooting = true;
	auto facts = resistanceDamageFacts(1, 100, 10);
	facts.defender.phantomIntegrity = 1;
	ASSERT_EQ(nativeDamage::calculate(shot, facts).damage.min, 200);
	shot.resistanceFacts.prepared = true;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 200);
	shot.resistanceFacts.magicUsedBasisPoints = 2500;
	EXPECT_EQ(nativeDamage::calculate(shot, facts).damage.min, 150);
}

TEST(ResistanceDamage, AWeakenedMagicalRetaliationIsOneFactorOfTheCalculation)
{
	DamageAttackInfo blow;
	blow.physicalDamage = false;
	blow.resistanceFacts.prepared = true;
	const auto facts = resistanceDamageFacts(1, 1000, 10);
	ASSERT_EQ(nativeDamage::calculate(blow, facts).damage.min, 1000);
	blow.resistanceFacts.dauntlessBasisPoints = 3000;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 700);
	blow.resistanceFacts.magicUsedBasisPoints = 5000;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 350);
}

TEST(ResistanceDamage, TheOlderProtectionOfThePayloadIsNotRead)
{
	const auto facts = resistanceDamageFacts(1, 1000, 10);
	auto blow = resistanceDamageBlow(2000);
	blow.physicalDamageReductionCapPercent = 80;
	blow.newHorizonsArmorerReductionPercent = 15;
	blow.formationFightingReductionPercent = 10;
	blow.intrinsicPhysicalDamageReductionPercent = 20;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 800);
	blow.resistanceUsedBasisPoints = -1;
	EXPECT_LT(nativeDamage::calculate(blow, facts).damage.min, 800);
	// Damage that is not physical never takes the Resistance of a blow.
	auto magical = resistanceDamageBlow(5000);
	magical.physicalDamage = false;
	EXPECT_EQ(nativeDamage::calculate(magical, facts).damage.min, 1000);
}

TEST(ResistanceDamage, APayloadWithoutAKindOrADefenderResolvesNothing)
{
	DamageAttackInfo blow;
	blow.physicalDamage = true;
	EXPECT_FALSE(resistance::kindOfAttack(blow).has_value());
	blow.damageKind = battle::DamageKind::RANGED;
	EXPECT_EQ(resistance::kindOfAttack(blow), resistance::Kind::RANGED);
	blow.damageKind = battle::DamageKind::MAGIC;
	EXPECT_FALSE(resistance::kindOfAttack(blow).has_value());
	blow.damageKind = battle::DamageKind::MELEE;
	EXPECT_EQ(resistance::usedForAttack(blow, resistance::Rules{}), -1);
	EXPECT_EQ(resistance::usedForAttack(blow, JsonNode()), -1);
	blow.newHorizonsArmorerReductionPercent = 15;
	blow.paviseDamageReductionPercent = 25;
	EXPECT_EQ(resistance::attackBasisPoints(blow, resistance::Kind::MELEE), 1500);
	// Pavise belongs to a Defending stack and is 15 under the Resistance rules.
	EXPECT_EQ(resistance::attackBasisPoints(blow, resistance::Kind::RANGED), 1500);
	blow.resistanceFacts.defenderDefending = true;
	EXPECT_EQ(resistance::attackBasisPoints(blow, resistance::Kind::RANGED), 3000);
}
