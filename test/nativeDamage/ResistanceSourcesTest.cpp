/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../battle/ResistanceTestRules.h"

#include "../../lib/battle/resistance/ResistanceAttack.h"
#include "../../lib/battle/resistance/ResistanceBonusBridge.h"
#include "../../lib/battle/resistance/ResistanceMagicPenetration.h"
#include "../../lib/battle/resistance/ResistanceMath.h"
#include "../../lib/battle/resistance/ResistanceSources.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../lib/combatScripts/NativeDamageFacts.h"
#include "../../lib/json/JsonNode.h"

// Data-free: every source of the table on a hand-built payload, with its final
// value, the kinds it protects against, additivity and the cap; then the
// combinations of the balance sheet that used to pass 50.

namespace
{
using ResistanceSourceId = resistance::PhysicalSource;

DamageAttackInfo resistanceSourcePayload(bool shooting, bool defending = true)
{
	DamageAttackInfo result;
	result.physicalDamage = true;
	result.shooting = shooting;
	result.damageKind = shooting ? battle::DamageKind::RANGED : battle::DamageKind::MELEE;
	result.resistanceFacts.prepared = true;
	result.resistanceFacts.defenderDefending = defending;
	return result;
}

int64_t resistanceOf(const DamageAttackInfo & payload, resistance::Kind kind)
{
	return resistance::payloadBasisPoints(payload, kind, resistance::SourceRole::RESISTANCE);
}

int64_t penetrationOf(const DamageAttackInfo & payload, resistance::Kind kind)
{
	return resistance::payloadBasisPoints(payload, kind, resistance::SourceRole::PENETRATION);
}

struct ResistanceSourceCase
{
	ResistanceSourceId id;
	int32_t melee;
	int32_t ranged;
};

/// Sets the source the way the older payload carries it today.
void resistanceSetToday(ResistanceSourceId id, DamageAttackInfo & p)
{
	switch(id)
	{
	case ResistanceSourceId::ARMORER: p.newHorizonsArmorerReductionPercent = 15; break;
	case ResistanceSourceId::FORMATION_FIGHTING: p.formationFightingReductionPercent = 10; break;
	case ResistanceSourceId::PAVISE: p.paviseDamageReductionPercent = 25; break;
	case ResistanceSourceId::BASTION: p.armorerBastionFinalDamageMultiplier = 70; break;
	case ResistanceSourceId::BATTLECRAFT_DEFEND:
		// Battlefield Mastery doubled the Expert rank (15 x 2 + 5); the rank value with Entrench is 20.
		p.battlecraftDefendReductionPercent = 35;
		p.resistanceFacts.battlecraftDefendPercent = 20;
		break;
	case ResistanceSourceId::BULWARK: p.resistanceFacts.bulwarkBasisPoints = 1600; break;
	case ResistanceSourceId::MIREBORN: p.resistanceFacts.mirebornBasisPoints = 500; break;
	case ResistanceSourceId::SHARED_COVER: p.resistanceFacts.sharedCoverBasisPoints = 800; break;
	case ResistanceSourceId::HOLDOUT: p.resistanceFacts.holdoutBasisPoints = 1000; break;
	case ResistanceSourceId::IMMOVABLE: p.bulwarkImmovableFinalDamageMultiplier = 75; break;
	case ResistanceSourceId::HOLD_THE_LINE: p.resistanceFacts.holdTheLinePercent = 16; break;
	case ResistanceSourceId::RIPOSTE: p.resistanceFacts.ripostePercent = 13; break;
	case ResistanceSourceId::PROTECT: p.resistanceFacts.protectPercent = 17; break;
	case ResistanceSourceId::SHIELD_OF_FAITH: p.resistanceFacts.shieldOfFaithPercent = 10; break;
	case ResistanceSourceId::CRISIS_COMMAND: p.commandBeneficiaryDamageMultiplierPercent = 80; break;
	case ResistanceSourceId::STONEBOUND: p.stoneboundPhysicalReductionBasisPoints = 1500; break;
	case ResistanceSourceId::BEDROCK: p.resistanceFacts.bedrockPercent = 10; break;
	case ResistanceSourceId::HEAVENLY_GALE: p.heavenlyGaleDamageReductionBasisPoints = 6500; break;
	case ResistanceSourceId::UNYIELDING_BONES: p.unyieldingBonesReductionBasisPoints = 1500; break;
	case ResistanceSourceId::USE_THE_GROUND: p.useTheGroundReductionBasisPoints = 1500; break;
	case ResistanceSourceId::GRAVEPLATE: p.resistanceFacts.graveplatePercent = 20; break;
	case ResistanceSourceId::STONE_SENTINEL:
		p.resistanceFacts.stoneSentinelPercent = 20;
		p.resistanceFacts.defenderHeroLevel = 20;
		break;
	case ResistanceSourceId::IRON_HIDE: p.ironHideReductionPercent = 30; break;
	case ResistanceSourceId::ARCANE_BULWARK: p.arcaneBulwarkReductionPercent = 10; break;
	case ResistanceSourceId::COVERING_FIRE: p.resistanceFacts.coveringFireBasisPoints = 1500; break;
	case ResistanceSourceId::DAPPLED_COVER: p.resistanceFacts.dappledCoverBasisPoints = 2000; break;
	case ResistanceSourceId::PHANTOM_FORM: p.resistanceFacts.phantomForm = true; break;
	case ResistanceSourceId::HARDENED: p.resistanceFacts.hardenedPermille = 200; break;
	default: break;
	}
}

// today's payload value (above) -> final Melee / Ranged points
const std::vector<ResistanceSourceCase> RESISTANCE_SOURCE_CASES{
	{ResistanceSourceId::ARMORER, 1500, 1500},
	{ResistanceSourceId::FORMATION_FIGHTING, 500, 500},
	{ResistanceSourceId::PAVISE, 0, 1500},
	{ResistanceSourceId::BASTION, 1500, 1500},
	{ResistanceSourceId::BATTLECRAFT_DEFEND, 2000, 2000},
	{ResistanceSourceId::BULWARK, 1600, 1600},
	{ResistanceSourceId::MIREBORN, 500, 500},
	{ResistanceSourceId::SHARED_COVER, 800, 800},
	{ResistanceSourceId::HOLDOUT, 1000, 1000},
	{ResistanceSourceId::IMMOVABLE, 1000, 1000},
	{ResistanceSourceId::HOLD_THE_LINE, 1500, 1500},
	{ResistanceSourceId::RIPOSTE, 1000, 0},
	{ResistanceSourceId::PROTECT, 1500, 1500},
	{ResistanceSourceId::SHIELD_OF_FAITH, 1000, 1000},
	{ResistanceSourceId::CRISIS_COMMAND, 1000, 1000},
	{ResistanceSourceId::STONEBOUND, 1000, 1000},
	{ResistanceSourceId::BEDROCK, 1000, 1000},
	{ResistanceSourceId::HEAVENLY_GALE, 0, 3500},
	{ResistanceSourceId::UNYIELDING_BONES, 1500, 1500},
	{ResistanceSourceId::USE_THE_GROUND, 1500, 1500},
	{ResistanceSourceId::GRAVEPLATE, 2000, 2000},
	{ResistanceSourceId::STONE_SENTINEL, 0, 1500},
	{ResistanceSourceId::HARDENED, 2000, 2000},
	{ResistanceSourceId::IRON_HIDE, 1500, 0},
	{ResistanceSourceId::ARCANE_BULWARK, 1000, 1000},
	{ResistanceSourceId::COVERING_FIRE, 0, 1500},
	{ResistanceSourceId::DAPPLED_COVER, 0, 2000},
	{ResistanceSourceId::PHANTOM_FORM, 5000, 5000},
};

Bonus resistanceBridgeBonus(BonusType type, int32_t value, const std::string & stacking = "",
	BonusValueType valueType = BonusValueType::ADDITIVE_VALUE, BonusSubtypeID subtype = BonusSubtypeID())
{
	Bonus result(BonusDuration::PERMANENT, type, BonusSource::OTHER, value, BonusSourceID(), subtype);
	result.stacking = stacking;
	result.valType = valueType;
	return result;
}

DamageAttackInfo resistanceWith(bool shooting, std::initializer_list<ResistanceSourceId> sources)
{
	auto payload = resistanceSourcePayload(shooting);
	for(const auto id : sources)
		resistanceSetToday(id, payload);
	return payload;
}
}

TEST(ResistanceSources, EverySourceGivesItsFinalValueToTheKindsItProtectsAgainst)
{
	std::set<ResistanceSourceId> covered;
	for(const auto & entry : RESISTANCE_SOURCE_CASES)
	{
		SCOPED_TRACE(std::string(resistance::row(entry.id).name));
		covered.insert(entry.id);
		auto blow = resistanceSourcePayload(false);
		auto shot = resistanceSourcePayload(true);
		resistanceSetToday(entry.id, blow);
		resistanceSetToday(entry.id, shot);
		EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), entry.melee);
		EXPECT_EQ(resistanceOf(shot, resistance::Kind::RANGED), entry.ranged);
		EXPECT_EQ(penetrationOf(blow, resistance::Kind::MELEE), 0);
		// Additive with any other source, and the pair is capped as one sum.
		if(entry.id == ResistanceSourceId::ARCANE_BULWARK)
		{
			blow.resistanceFacts.bedrockPercent = 10;
		}
		else
		{
			blow.arcaneBulwarkReductionPercent = 10;
		}
		EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), entry.melee + 1000);
		blow.resistanceFacts.phantomForm = true;
		EXPECT_EQ(resistance::effectiveBasisPoints(resistanceOf(blow, resistance::Kind::MELEE)), 5000);
		EXPECT_FALSE(resistance::payloadSourceLabel(entry.id).empty());
	}
	// Every Resistance row of the table has a case here.
	for(size_t index = 0; index < static_cast<size_t>(ResistanceSourceId::COUNT); ++index)
	{
		const auto & entry = resistance::row(static_cast<ResistanceSourceId>(index));
		EXPECT_EQ(static_cast<size_t>(entry.id), index);
		if(entry.role == resistance::SourceRole::RESISTANCE)
		{
			EXPECT_TRUE(covered.contains(entry.id)) << entry.name;
		}
	}
}

TEST(ResistanceSources, CeilingsAndFormulasOfTheBalanceSheet)
{
	auto payload = resistanceSourcePayload(true);
	// Heavenly Gale carries its final min(35, 25 + 0.10 SP); the row only holds the ceiling.
	for(const auto & [carried, expected] : {std::pair{2500, 2500}, std::pair{2900, 2900}, std::pair{3500, 3500}, std::pair{6500, 3500}})
	{
		auto gale = resistanceSourcePayload(true);
		gale.heavenlyGaleDamageReductionBasisPoints = carried;
		EXPECT_EQ(resistanceOf(gale, resistance::Kind::RANGED), expected);
	}
	// Hold the Line!: ceiling 15, 20 with Shield Master.
	payload.resistanceFacts.holdTheLinePercent = 21;
	EXPECT_EQ(resistanceOf(payload, resistance::Kind::RANGED), 1500);
	payload.resistanceFacts.shieldMaster = true;
	EXPECT_EQ(resistanceOf(payload, resistance::Kind::RANGED), 2000);
	payload.resistanceFacts.holdTheLinePercent = 12;
	EXPECT_EQ(resistanceOf(payload, resistance::Kind::RANGED), 1200);
	// Armorer keeps 5 / 10 / 15; Stonebound stops at 10.
	for(const int rank : {5, 10, 15})
	{
		auto armored = resistanceSourcePayload(false);
		armored.newHorizonsArmorerReductionPercent = rank;
		EXPECT_EQ(resistanceOf(armored, resistance::Kind::MELEE), rank * 100);
	}
	auto stone = resistanceSourcePayload(false);
	stone.stoneboundPhysicalReductionBasisPoints = 750;
	EXPECT_EQ(resistanceOf(stone, resistance::Kind::MELEE), 750);
}

TEST(ResistanceSources, StanceSourcesAskOnePredicate)
{
	for(const bool defending : {true, false})
	{
		auto shot = resistanceSourcePayload(true, defending);
		shot.paviseDamageReductionPercent = 25;
		shot.battlecraftDefendReductionPercent = 15;
		shot.resistanceFacts.battlecraftDefendPercent = 15;
		shot.resistanceFacts.bulwarkBasisPoints = 1600;
		shot.resistanceFacts.stoneSentinelPercent = 20;
		shot.resistanceFacts.defenderHeroLevel = 20;
		shot.newHorizonsArmorerReductionPercent = 15;
		EXPECT_EQ(resistance::countsAsDefending(shot), defending);
		EXPECT_EQ(resistanceOf(shot, resistance::Kind::RANGED), defending ? 1500 + 1500 + 1600 + 1500 + 1500 : 1500);
	}
}

TEST(ResistanceSources, TheOlderIgnoreScalarsArePenetrationPoints)
{
	auto blow = resistanceSourcePayload(false);
	blow.defensiveStanceDamageReductionIgnorePercent = 50;
	blow.legacyPhysicalDamageReductionIgnorePercent = 20;
	blow.coordinatedPhysicalProtectionIgnorePercent = 30;
	EXPECT_EQ(penetrationOf(blow, resistance::Kind::MELEE), 1500 + 1000 + 1500);
	EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), 0);
	auto shot = resistanceSourcePayload(true);
	shot.defensiveStanceDamageReductionIgnorePercent = 50;
	shot.legacyPhysicalDamageReductionIgnorePercent = 20;
	EXPECT_EQ(penetrationOf(shot, resistance::Kind::RANGED), 1000);
	// Breakthrough pierces a Defending target only.
	auto moving = resistanceSourcePayload(false, false);
	moving.defensiveStanceDamageReductionIgnorePercent = 50;
	EXPECT_EQ(penetrationOf(moving, resistance::Kind::MELEE), 0);
}

TEST(ResistanceSources, AWeakenedRetaliationIsTheStrongestSourceAndNoResistance)
{
	auto blow = resistanceSourcePayload(false);
	EXPECT_EQ(resistance::weakenedRetaliationBasisPoints(blow), 0);
	blow.resistanceFacts.evasiveFlightPercent = 45;
	EXPECT_EQ(resistance::weakenedRetaliationBasisPoints(blow), 3000);
	// Dauntless Assault: 20 + 0.1 x Faith, here Faith 150.
	blow.resistanceFacts.dauntlessBasisPoints = 3500;
	EXPECT_EQ(resistance::weakenedRetaliationBasisPoints(blow), 3500);
	blow.resistanceFacts.feintPercent = 40;
	EXPECT_EQ(resistance::weakenedRetaliationBasisPoints(blow), 4000);
	// Every source at its strongest: the older ceilings of 60 give 50, once.
	blow.resistanceFacts.feintPercent = 60;
	blow.resistanceFacts.dauntlessBasisPoints = 6000;
	blow.resistanceFacts.startled = true;
	EXPECT_EQ(resistance::weakenedRetaliationBasisPoints(blow), 5000);
	blow.resistanceFacts = resistance::AttackFacts{};
	blow.resistanceFacts.prepared = true;
	blow.resistanceFacts.startled = true;
	EXPECT_EQ(resistance::weakenedRetaliationBasisPoints(blow), 5000);
	blow.resistanceFacts.feintPercent = 60;
	blow.resistanceFacts.dauntlessBasisPoints = 6000;
	EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), 0);
	// It multiplies the blow beside Resistance and is not capped with it.
	nativeDamage::Facts facts;
	facts.attacker.minDamage = facts.attacker.maxDamage = 1;
	facts.attacker.count = 1000;
	facts.defender.count = 1000;
	facts.defender.maxHealth = facts.defender.firstHealth = 10;
	blow.resistanceUsedBasisPoints = 5000;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 250);
	// A prepared blow that meets no Resistance (it names the Magic kind): Startle and
	// Hardened are the multipliers they were; Feint and Dauntless Assault return
	// through the older steps outside this function.
	blow.resistanceUsedBasisPoints = -1;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 500);
	blow.resistanceFacts.hardenedPermille = 200;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 400);
	blow.resistanceFacts.startled = false;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 800);
	// Neither applies to a payload that was not prepared under the rules.
	blow.resistanceFacts.startled = true;
	blow.resistanceFacts.prepared = false;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 1000);
}

TEST(ResistanceSources, ProtectionThatWasAMultiplierOfItsOwnNoLongerMultiplies)
{
	nativeDamage::Facts facts;
	facts.attacker.minDamage = facts.attacker.maxDamage = 1;
	facts.attacker.count = 1000;
	facts.defender.count = 1000;
	facts.defender.maxHealth = facts.defender.firstHealth = 10;
	auto blow = resistanceWith(false, {ResistanceSourceId::BASTION, ResistanceSourceId::IMMOVABLE, ResistanceSourceId::CRISIS_COMMAND});
	blow.sylvanDefenseMultipliers = {80, 85};
	const auto older = nativeDamage::calculate(blow, facts).damage.min;
	EXPECT_EQ(older, 285); // 0.70 x 0.75 x 0.80 x 0.80 x 0.85
	blow.resistanceUsedBasisPoints = resistance::usedBasisPoints(
		resistance::effectiveBasisPoints(resistanceOf(blow, resistance::Kind::MELEE)), 0);
	EXPECT_EQ(blow.resistanceUsedBasisPoints, 3500);
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 650);
	// A Phantom: 50 inside the cap instead of a quarter outside it.
	auto phantom = resistanceWith(false, {ResistanceSourceId::PHANTOM_FORM});
	facts.defender.phantomIntegrity = 100000;
	EXPECT_EQ(nativeDamage::calculate(phantom, facts).damage.min, 250);
	phantom.resistanceUsedBasisPoints = resistance::effectiveBasisPoints(resistanceOf(phantom, resistance::Kind::MELEE));
	EXPECT_EQ(nativeDamage::calculate(phantom, facts).damage.min, 500);
}

TEST(ResistanceSources, AnUnpreparedPhysicalPayloadIsRefusedUnderTheRules)
{
	JsonNode rules;
	rules["rulesetVersion"].Integer() = 3;
	resistanceRulesForTests::optIn(rules);
	if(!resistance::rulesActive(rules))
		GTEST_SKIP() << "the minimal rules document is not an active ruleset here";
	DamageAttackInfo unprepared;
	unprepared.physicalDamage = true;
	EXPECT_THROW(resistance::usedForAttack(unprepared, rules), std::logic_error);
}

TEST(ResistanceBridge, OlderProtectionBonusesTakeTheirFinalValues)
{
	const auto basis = BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS;
	const auto general = BonusType::GENERAL_DAMAGE_REDUCTION;
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 7500)), 5000); // Living Armor
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 3500, "new-horizons:elementalTides:earth")), 2000);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 2500, "new-horizons:elementalTides:earth")), 1500);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 1500, "new-horizons:elementalTides:earth")), 1000);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 1750, "new-horizons:elementalTides:earth")), 1000);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 1000, "new-horizons:elementalTides:ebb")), 1000);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 1500, "new-horizons:shroudOfMalassa.evasiveShroud")), 1500);
	// Treantmoot and Avlee's Gift carry their final value (10 + 0.5 per level, at most 20).
	const std::string treantmoot = "new-horizons:ordinary-passive:core:ryland:dendroidProtection";
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 1050, treantmoot)), 1050);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 2000, treantmoot)), 2000);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 1250, "new-horizons:conflux:core:ciele:physical")), 1250);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 3000, "new-horizons:conflux:core:erdamon:physical")), 1500);
	// Shield of Chaos: min(80, 50 + 0.15 SP) as "largest only" becomes min(50, 35 + 0.15 SP).
	// "The largest only" from anything but the Shield of Chaos spell keeps its own number:
	// 30% is 30 points, never read through the spell's formula.
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 3000, "", BonusValueType::INDEPENDENT_MAX)), 3000);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 1500, "", BonusValueType::INDEPENDENT_MAX)), 1500);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, 5750, "", BonusValueType::INDEPENDENT_MAX)), 5000);
	EXPECT_FALSE(resistance::isShieldOfChaos(resistanceBridgeBonus(basis, 5750, "", BonusValueType::INDEPENDENT_MAX)));
	// Specialties that grow with the hero: Sorsha 10 + level / 2 up to 25, Marius 8 + level / 2 up to 20.
	const auto sorsha = resistanceBridgeBonus(general, 40, "new-horizons:ordinary-creature-specialty:core:sorsha:shieldAndSword", BonusValueType::BASE_NUMBER);
	const auto marius = resistanceBridgeBonus(general, 20, "new-horizons:ordinary-creature-specialty:core:marius:demonicSolidarity", BonusValueType::BASE_NUMBER);
	// Whole points, rounded down: an odd level gives what the even level below it gives.
	EXPECT_EQ(resistance::bridgedValue(sorsha, 1), 1000);
	EXPECT_EQ(resistance::bridgedValue(sorsha, 2), 1100);
	EXPECT_EQ(resistance::bridgedValue(sorsha, 3), 1100);
	EXPECT_EQ(resistance::bridgedValue(sorsha, 10), 1500);
	EXPECT_EQ(resistance::bridgedValue(sorsha, 29), 2400);
	EXPECT_EQ(resistance::bridgedValue(sorsha, 30), 2500);
	EXPECT_EQ(resistance::bridgedValue(sorsha, 60), 2500);
	EXPECT_EQ(resistance::bridgedValue(marius, 1), 800);
	EXPECT_EQ(resistance::bridgedValue(marius, 7), 1100);
	EXPECT_EQ(resistance::bridgedValue(marius, 23), 1900);
	EXPECT_EQ(resistance::bridgedValue(marius, 24), 2000);
	EXPECT_EQ(resistance::bridgedValue(marius, 40), 2000);
	EXPECT_EQ(resistance::levelGrownBasisPoints(500, 1, 1500), 500); // Stone Sentinel
	EXPECT_EQ(resistance::levelGrownBasisPoints(500, 19, 1500), 1400);
	EXPECT_EQ(resistance::levelGrownBasisPoints(500, 20, 1500), 1500);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(general, 50)), 5000);
	const auto shield = resistanceBridgeBonus(general, 30, "", BonusValueType::ADDITIVE_VALUE, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee));
	const auto airShield = resistanceBridgeBonus(general, 25, "", BonusValueType::ADDITIVE_VALUE, BonusSubtypeID(BonusCustomSubtype::damageTypeRanged));
	const auto statue = resistanceBridgeBonus(general, 50);
	EXPECT_TRUE(resistance::bridgedAgainst(shield, resistance::Kind::MELEE));
	EXPECT_FALSE(resistance::bridgedAgainst(shield, resistance::Kind::RANGED));
	EXPECT_TRUE(resistance::bridgedAgainst(airShield, resistance::Kind::RANGED));
	EXPECT_FALSE(resistance::bridgedAgainst(airShield, resistance::Kind::MELEE));
	EXPECT_TRUE(resistance::bridgedAgainst(statue, resistance::Kind::MELEE));
	EXPECT_TRUE(resistance::bridgedAgainst(statue, resistance::Kind::RANGED));
	EXPECT_FALSE(resistance::bridgedAgainst(statue, resistance::Kind::MAGIC));
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(BonusType::RESISTANCE, 2000)), 0);
	EXPECT_EQ(resistance::bridgedValue(resistanceBridgeBonus(basis, -500)), 0);
}

namespace
{
struct ResistanceOverflowRow
{
	const char * combination;
	resistance::Kind kind;
	/// The sheet's new sources in points, in its own order.
	std::vector<double> sources;
	double sum;
	double effective;
};

// balance_overflow_before_after.csv, columns new_sources / new_sum / new_effective.
const std::vector<ResistanceOverflowRow> RESISTANCE_OVERFLOW_ROWS{
	{"Diamond Golem alone", resistance::Kind::MAGIC, {50}, 50, 50},
	{"Wisp alone", resistance::Kind::MAGIC, {50}, 50, 50},
	{"Gold Golem alone", resistance::Kind::MAGIC, {50}, 50, 50},
	{"Iron Golem alone", resistance::Kind::MAGIC, {50}, 50, 50},
	{"Stone Golem + Holy Armor (SP 50)", resistance::Kind::MAGIC, {40, 32.5}, 72.5, 50},
	{"Holy Armor at its own ceiling", resistance::Kind::MAGIC, {40}, 40, 40},
	{"Shield of Chaos + Paradox Shield (SP 200)", resistance::Kind::MAGIC, {50}, 50, 50},
	{"Spellward x2 + Warded Ranks + Water Veil + Elemental Ward", resistance::Kind::MAGIC, {15, 10, 15, 15}, 55, 50},
	{"Pegasus under Aeris, hero level 19", resistance::Kind::MAGIC, {39}, 39, 39},
	{"Living Armor alone", resistance::Kind::MELEE, {50}, 50, 50},
	{"Phantom alone", resistance::Kind::MELEE, {50}, 50, 50},
	{"Shield of Chaos (SP 100)", resistance::Kind::MELEE, {50}, 50, 50},
	{"Armorer + Formation + Defend/Entrench + Hold the Line", resistance::Kind::MELEE, {15, 5, 20, 20}, 60, 50},
	{"same + Bastion, first hit", resistance::Kind::MELEE, {15, 5, 20, 20, 15}, 75, 50},
	{"Fortress: Bulwark + Mireborn + Armorer + Defend + Immovable", resistance::Kind::MELEE, {16, 5, 15, 15, 10}, 61, 50},
	{"Tazar: Bulwark + Holdout + Armorer", resistance::Kind::MELEE, {16, 5, 10, 15}, 46, 46},
	{"Conflux: Earth tide + Bedrock + Stonebound + Armorer", resistance::Kind::MELEE, {20, 10, 10, 15}, 55, 50},
	{"Sorsha Shield and Sword + Armorer", resistance::Kind::MELEE, {25, 15}, 40, 40},
	{"Skeletons: Graveplate + Unyielding Bones + Armorer", resistance::Kind::MELEE, {20, 15, 15}, 50, 50},
	{"Dendroids: Treantmoot + Armorer + Defend", resistance::Kind::MELEE, {20, 15, 15}, 50, 50},
	{"Petrified + Armorer", resistance::Kind::MELEE, {50, 15}, 65, 50},
	{"Heavenly Gale (SP 100) alone", resistance::Kind::RANGED, {35}, 35, 35},
	{"Heavenly Gale (SP 100) + Armorer", resistance::Kind::RANGED, {35, 15}, 50, 50},
	{"Pavise + Defend/Entrench + Armorer + Stone Sentinel", resistance::Kind::RANGED, {15, 20, 15, 15}, 65, 50},
	{"Sylvan: Dappled Cover + Lucky Recovery + Armorer", resistance::Kind::RANGED, {20, 15, 15}, 50, 50},
};
}

TEST(ResistanceOverflow, TheTwentyFiveCombinationsOfTheSheetResolveToItsTotals)
{
	ASSERT_EQ(RESISTANCE_OVERFLOW_ROWS.size(), 25u);
	for(const auto & entry : RESISTANCE_OVERFLOW_ROWS)
	{
		SCOPED_TRACE(entry.combination);
		std::vector<resistance::Source> sources;
		for(const double points : entry.sources)
			sources.push_back(resistance::Source{BonusSource::OTHER, BonusSourceID(), "", static_cast<int32_t>(std::lround(points * 100)), false});
		const auto result = resistance::resolve(entry.kind, sources);
		EXPECT_EQ(result.rawBasisPoints, std::lround(entry.sum * 100));
		EXPECT_EQ(result.effectiveBasisPoints, std::lround(entry.effective * 100));
		// Effective health: 1 / (1 - Resistance); the cap is exactly x2.
		EXPECT_EQ(resistance::applyToDamage(10000, result), 10000 - result.effectiveBasisPoints);
	}
}

TEST(ResistanceOverflow, ThePhysicalCombinationsComeOutOfTheTableWithTheSameTotals)
{
	using enum resistance::PhysicalSource;
	const auto melee = [](const DamageAttackInfo & p) { return resistanceOf(p, resistance::Kind::MELEE); };
	const auto ranged = [](const DamageAttackInfo & p) { return resistanceOf(p, resistance::Kind::RANGED); };
	// Armorer 15 + Formation 5 + Defend/Entrench 20 + Hold the Line 20 (Shield Master), then Bastion 15.
	auto line = resistanceWith(false, {ARMORER, FORMATION_FIGHTING, BATTLECRAFT_DEFEND});
	line.resistanceFacts.holdTheLinePercent = 21;
	line.resistanceFacts.shieldMaster = true;
	EXPECT_EQ(melee(line), 6000);
	line.armorerBastionFinalDamageMultiplier = 70;
	EXPECT_EQ(melee(line), 7500);
	// Fortress first hit: Bulwark 16 + Mireborn 5 + Armorer 15 + Defend 15 + Immovable 10.
	auto fortress = resistanceWith(false, {BULWARK, MIREBORN, ARMORER, IMMOVABLE});
	fortress.battlecraftDefendReductionPercent = 15;
	fortress.resistanceFacts.battlecraftDefendPercent = 15;
	EXPECT_EQ(melee(fortress), 6100);
	// Tazar: Bulwark 16 + Mireborn 5 + Holdout 10 + Armorer 15 stays under the cap.
	EXPECT_EQ(melee(resistanceWith(false, {BULWARK, MIREBORN, HOLDOUT, ARMORER})), 4600);
	// Skeletons: three sources reach exactly 50.
	EXPECT_EQ(melee(resistanceWith(false, {GRAVEPLATE, UNYIELDING_BONES, ARMORER})), 5000);
	EXPECT_EQ(ranged(resistanceWith(true, {HEAVENLY_GALE})), 3500);
	EXPECT_EQ(ranged(resistanceWith(true, {HEAVENLY_GALE, ARMORER})), 5000);
	auto gargoyles = resistanceWith(true, {PAVISE, BATTLECRAFT_DEFEND, ARMORER, STONE_SENTINEL});
	EXPECT_EQ(ranged(gargoyles), 6500);
	// Dappled Cover is the one Sylvan cover source: its stronger variant 20 and the Armorer 15.
	EXPECT_EQ(ranged(resistanceWith(true, {DAPPLED_COVER, ARMORER})), 3500);
	EXPECT_EQ(melee(resistanceWith(false, {PHANTOM_FORM})), 5000);
}

TEST(ResistanceSources, AnArmorerSpecialistMayReachTwentyAndEveryoneElseFifteen)
{
	auto blow = resistanceSourcePayload(false);
	// Expert rank 15 raised by the specialty: 15 x 1.40 = 21 on the older payload.
	blow.newHorizonsArmorerReductionPercent = 21;
	EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), 1500);
	blow.resistanceFacts.armorerSpecialist = true;
	EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), 2000);
	blow.newHorizonsArmorerReductionPercent = 12; // Advanced with a young specialist
	EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), 1200);
}

TEST(ResistanceSources, BattlefieldMasteryGivesDefenseInPlaceOfASecondDefendValue)
{
	nativeDamage::Facts facts;
	facts.attacker.minDamage = facts.attacker.maxDamage = 1;
	facts.attacker.count = 1000;
	facts.attacker.attack = 10;
	facts.defender.count = 1000;
	facts.defender.defense = 10;
	facts.defender.maxHealth = facts.defender.firstHealth = 10;
	auto blow = resistanceSourcePayload(false);
	blow.attackFactorPerPoint = 0.05;
	blow.attackFactorCap = 4.0;
	blow.defenseFactorPerPoint = 0.025;
	blow.defenseFactorCap = 0.7;
	// Basic rank doubled by the mastery: 10 on the older payload, 5 by rank.
	blow.battlecraftDefendReductionPercent = 10;
	blow.resistanceFacts.battlecraftDefendPercent = 5;
	EXPECT_EQ(resistanceOf(blow, resistance::Kind::MELEE), 500);
	blow.resistanceUsedBasisPoints = 500;
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 950);
	blow.resistanceFacts.masteryDefense = resistance::MASTERY_DEFENSE;
	// +4 Defense: 4 x 2.5% less before the Resistance.
	EXPECT_EQ(nativeDamage::calculate(blow, facts).damage.min, 855);
}

TEST(ResistanceSources, LevelGrownSpecialtiesAtHeroLevelsOneTenTwentyAndThirty)
{
	const std::array<int, 4> levels{1, 10, 20, 30};
	// Sorsha min(25, 10 + level / 2), Marius min(20, 8 + level / 2), Stone Sentinel min(15, 5 + level / 2).
	const std::array<int32_t, 4> sorsha{1000, 1500, 2000, 2500};
	const std::array<int32_t, 4> marius{800, 1300, 1800, 2000};
	const std::array<int32_t, 4> sentinel{500, 1000, 1500, 1500};
	// Avlee's Gift and Treantmoot: 10 + exactly 0.5 per level, at most 20.
	const std::array<int32_t, 4> halfPoint{1050, 1500, 2000, 2000};
	for(size_t index = 0; index < levels.size(); ++index)
	{
		SCOPED_TRACE(levels[index]);
		EXPECT_EQ(resistance::levelGrownBasisPoints(1000, levels[index], 2500), sorsha[index]);
		EXPECT_EQ(resistance::levelGrownBasisPoints(800, levels[index], 2000), marius[index]);
		EXPECT_EQ(resistance::levelGrownBasisPoints(500, levels[index], 1500), sentinel[index]);
		EXPECT_EQ(resistance::halfPointPerLevelBasisPoints(resistance::AVLEES_GIFT_BASE_BASIS_POINTS, levels[index],
			resistance::AVLEES_GIFT_CEILING_BASIS_POINTS), halfPoint[index]);
		EXPECT_EQ(resistance::halfPointPerLevelBasisPoints(resistance::TREANTMOOT_BASE_BASIS_POINTS, levels[index],
			resistance::TREANTMOOT_CEILING_BASIS_POINTS), halfPoint[index]);
	}
	// The sheet's example: 12.5 at level 5.
	EXPECT_EQ(resistance::halfPointPerLevelBasisPoints(1000, 5, 2000), 1250);
	// Annihilator 10 and Overwhelming Formula 15 points of penetration.
	EXPECT_EQ(resistance::ANNIHILATOR_PENETRATION_BASIS_POINTS, 1000);
	EXPECT_EQ(resistance::OVERWHELMING_FORMULA_PENETRATION_BASIS_POINTS, 1500);
}
