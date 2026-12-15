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
