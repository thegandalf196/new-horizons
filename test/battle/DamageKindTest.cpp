/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../../lib/battle/resistance/DamageClassification.h"

// Data-free: how a producer's facts become a damage kind, and which Resistance
// answers each kind. The rules are constant expressions, so most of this file
// is checked by the compiler.

namespace damageKindRules
{
using battle::DamageClass;
using battle::DamageKind;

static_assert(battle::strikeDamageClass(true, false) == DamageClass::MELEE);
static_assert(battle::strikeDamageClass(true, true) == DamageClass::RANGED);
// A spell-like attack stays magical until the cutover reclassifies shots.
static_assert(battle::strikeDamageClass(false, true) == DamageClass::MAGICAL);
static_assert(battle::strikeDamageClass(false, false) == DamageClass::MAGICAL);

static_assert(battle::damageKind(DamageClass::MELEE) == DamageKind::MELEE);
static_assert(battle::damageKind(DamageClass::RANGED) == DamageKind::RANGED);
static_assert(battle::damageKind(DamageClass::MAGICAL) == DamageKind::MAGIC);
// Physical harm that is neither a blow nor a shot, health costs and anything
// a producer did not class take no Resistance.
static_assert(battle::damageKind(DamageClass::PHYSICAL) == DamageKind::UNCLASSIFIED);
static_assert(battle::damageKind(DamageClass::HEALTH_COST) == DamageKind::UNCLASSIFIED);
static_assert(battle::damageKind(DamageClass::UNCLASSIFIED) == DamageKind::UNCLASSIFIED);

static_assert(battle::spellDamageKind(true) == DamageKind::MAGIC);
static_assert(battle::spellDamageKind(false) == DamageKind::UNCLASSIFIED);

static_assert(resistance::kindFor(DamageKind::MELEE) == resistance::Kind::MELEE);
static_assert(resistance::kindFor(DamageKind::RANGED) == resistance::Kind::RANGED);
static_assert(resistance::kindFor(DamageKind::MAGIC) == resistance::Kind::MAGIC);
static_assert(!resistance::kindFor(DamageKind::UNCLASSIFIED));
}

TEST(DamageKindTest, AContextCarriesTheKindOfItsClass)
{
	using battle::DamageClass;
	using battle::DamageKind;
	EXPECT_EQ(battle::damageKind(battle::DamageContext{DamageClass::RANGED, battle::DamageOrigin::CREATURE_STRIKE}), DamageKind::RANGED);
	EXPECT_EQ(battle::damageKind(battle::DamageContext{DamageClass::MAGICAL, battle::DamageOrigin::PERIODIC}), DamageKind::MAGIC);
	EXPECT_EQ(battle::damageKind(battle::DamageContext{DamageClass::PHYSICAL, battle::DamageOrigin::PERIODIC}), DamageKind::UNCLASSIFIED);
	EXPECT_EQ(battle::damageKind(battle::DamageContext{}), DamageKind::UNCLASSIFIED);
}

TEST(DamageKindTest, EveryKindHasAName)
{
	using battle::DamageKind;
	EXPECT_STREQ(battle::damageKindName(DamageKind::MELEE), "melee");
	EXPECT_STREQ(battle::damageKindName(DamageKind::RANGED), "ranged");
	EXPECT_STREQ(battle::damageKindName(DamageKind::MAGIC), "magic");
	EXPECT_STREQ(battle::damageKindName(DamageKind::UNCLASSIFIED), "unclassified");
}

TEST(DamageKindTest, ShieldsCoverEveryPhysicalClassAlike)
{
	using battle::DamageClass;
	for(const auto covered : {DamageClass::PHYSICAL, DamageClass::MELEE, DamageClass::RANGED, DamageClass::MAGICAL})
		EXPECT_TRUE(battle::redemptionCovers(battle::DamageContext{covered, battle::DamageOrigin::OTHER}));
	for(const auto bare : {DamageClass::UNCLASSIFIED, DamageClass::HEALTH_COST})
		EXPECT_FALSE(battle::redemptionCovers(battle::DamageContext{bare, battle::DamageOrigin::OTHER}));
}
