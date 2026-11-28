/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/combatScripts/NativeDamageFacts.h"
#include "../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/bonuses/OwnedBonusPayloads.h"
#include "../../lib/serializer/CMemorySerializer.h"

TEST(PreciseOutgoingDamage, HalfPercentSurvivesTheFinalCommonMultiplierAndAddsToOrdinaryPremium)
{
	nativeDamage::Facts facts;
	facts.attacker.minDamage = facts.attacker.maxDamage = 1000;
	facts.attacker.count = 1;
	facts.defender.count = 1000;
	facts.defender.maxHealth = facts.defender.firstHealth = 1000;
	facts.attacker.values[static_cast<size_t>(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE)] = 55;
	EXPECT_EQ(nativeDamage::calculate(DamageAttackInfo{}, facts).damage.min, 1055);
	facts.attacker.values[static_cast<size_t>(BonusType::GENERAL_DAMAGE_PREMY)] = 25;
	EXPECT_EQ(nativeDamage::calculate(DamageAttackInfo{}, facts).damage.min, 1305);
	facts.attacker.values[static_cast<size_t>(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE)] = 0;
	EXPECT_EQ(nativeDamage::calculate(DamageAttackInfo{}, facts).damage.min, 1250);
	facts.attacker.values[static_cast<size_t>(BonusType::GENERAL_DAMAGE_PREMY)] = 0;
	facts.attacker.values[static_cast<size_t>(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE)] = 55;
	facts.attacker.bonuses.set(static_cast<size_t>(BonusType::SIEGE_WEAPON));
	DamageAttackInfo machine;
	machine.machineBaseDamage = 1000;
	machine.shooting = true;
	EXPECT_EQ(nativeDamage::calculate(machine, facts).damage.min, 1055);
	facts.defender.count = 0;
	EXPECT_EQ(nativeDamage::calculate(machine, facts).kills.min, 0);
}

TEST(PreciseOutgoingDamage, CurrentOwnedCopiesPreserveValueAndOlderWritersRejectIt)
{
	auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::GENERAL_DAMAGE_PREMY_PERMILLE, BonusSource::HERO_SPECIAL, 55, BonusSourceID());
	EXPECT_NO_THROW(ownedBonusPayloads::copy({bonus}));
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_MARCH_LEFT;
	EXPECT_THROW(bonus->serialize(old.oser), std::runtime_error);
	CMemorySerializer current;
	current.oser & *bonus;
	Bonus restored;
	current.iser & restored;
	EXPECT_EQ(restored.type, BonusType::GENERAL_DAMAGE_PREMY_PERMILLE);
	EXPECT_EQ(restored.val, 55);
	EXPECT_EQ(restored.duration, BonusDuration::ONE_BATTLE);
}

TEST(PreciseOutgoingDamage, WagonFractionSurvivesSamplingAndReducedActivation)
{
	nativeDamage::Facts facts;
	facts.attacker.count = 1;
	facts.attacker.bonuses.set(static_cast<size_t>(BonusType::SIEGE_WEAPON));
	facts.defender.count = 1000;
	facts.defender.maxHealth = facts.defender.firstHealth = 1000;
	DamageAttackInfo machine;
	machine.machineBaseDamage = 200;
	machine.machineEquipmentDamage = 15.25;
	machine.ordinaryCreatureSpecialtyDamagePercent = 800;
	machine.activationOutputPercent = 50;
	// (200 + 15.25)*8*0.5 = 861; truncating equipment early yields 860.
	EXPECT_EQ(nativeDamage::calculate(machine, facts).damage.min, 861);
	machine.sampledBaseDamage = 200;
	EXPECT_EQ(nativeDamage::calculate(machine, facts).damage.min, 861);
	machine.machineEquipmentDamage = 0;
	EXPECT_EQ(nativeDamage::calculate(machine, facts).damage.min, 800);
}
