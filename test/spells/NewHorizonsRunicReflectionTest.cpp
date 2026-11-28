/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/spells/NewHorizonsRunicReflection.h"
#include "../../lib/spells/ResistanceSample.h"
#include "../../lib/spells/effects/native/Damage.h"
#include "../../lib/spells/effects/native/LifeDrain.h"
#include <array>

namespace runic = newHorizonsRunicReflection;
namespace
{
std::array<int, 3> outcomes(int total, int native, bool legal = true)
{
	std::array<int, 3> result{};
	for(int sample = 0; sample != 100; ++sample)
		++result.at(static_cast<size_t>(runic::outcome(total, native, sample, legal)));
	return result;
}
}
TEST(RunicReflectionPolicyTest, NativeDwarfAndBattleDwarfReplaceRatherThanAddResistance)
{
	EXPECT_EQ(outcomes(20, 20), (std::array<int, 3>{80, 0, 20}));
	EXPECT_EQ(outcomes(40, 40), (std::array<int, 3>{60, 0, 40}));
	EXPECT_EQ(outcomes(55, 20), (std::array<int, 3>{45, 35, 20}));
	EXPECT_EQ(outcomes(55, 40), (std::array<int, 3>{45, 15, 40}));
}
TEST(RunicReflectionPolicyTest, EffectiveResistanceCapsTheNativeReflectionBand)
{
	EXPECT_EQ(outcomes(10, 40), (std::array<int, 3>{90, 0, 10}));
	EXPECT_EQ(outcomes(0, 40), (std::array<int, 3>{100, 0, 0}));
	EXPECT_EQ(outcomes(-5, 40), (std::array<int, 3>{100, 0, 0}));
	EXPECT_EQ(outcomes(150, 20), (std::array<int, 3>{0, 100, 0}));
	EXPECT_EQ(outcomes(100, 40), (std::array<int, 3>{0, 100, 0}));
	EXPECT_EQ(runic::reflectionChance(100, 40), 0);
	EXPECT_EQ(outcomes(30, 0), (std::array<int, 3>{70, 30, 0}));
}
TEST(RunicReflectionPolicyTest, IllegalOrAlreadyReflectedShareRetainsTheSameResistanceOutcome)
{
	EXPECT_EQ(outcomes(55, 40, false), (std::array<int, 3>{45, 55, 0}));
	EXPECT_EQ(runic::outcome(55, 40, 39, true), runic::Outcome::Reflect);
	EXPECT_EQ(runic::outcome(55, 40, 40, true), runic::Outcome::Resist);
	EXPECT_EQ(runic::outcome(55, 40, 54, true), runic::Outcome::Resist);
	EXPECT_EQ(runic::outcome(55, 40, 55, true), runic::Outcome::Apply);
}
TEST(RunicReflectionPolicyTest, RejectsSamplesOutsideTheExistingResistanceDie)
{
	EXPECT_THROW(runic::outcome(20, 20, -1, true), std::invalid_argument);
	EXPECT_THROW(runic::outcome(20, 20, 100, true), std::invalid_argument);
}

TEST(RunicReflectionPolicyTest, NativeLifeDrainRequiresItsDistinctPairContractWhileUnknownDamageStaysUnattested)
{
	spells::effects::native::Damage ordinary;
	spells::effects::native::LifeDrain paired;
	struct ForeignDamage final : spells::effects::native::Damage {} foreign;
	EXPECT_EQ(ordinary.resistanceShareKind(), spells::effects::ResistanceShareKind::Damage);
	EXPECT_EQ(paired.resistanceShareKind(), spells::effects::ResistanceShareKind::LifeDrain);
	EXPECT_EQ(foreign.resistanceShareKind(), spells::effects::ResistanceShareKind::Unsupported);
}

TEST(RunicReflectionPolicyTest, FractionalResistancePartitionsOneTypedSampleWithoutRounding)
{
	EXPECT_EQ(runic::outcomeBasisPoints(2220, 20, 1999, true), runic::Outcome::Reflect);
	EXPECT_EQ(runic::outcomeBasisPoints(2220, 20, 2000, true), runic::Outcome::Resist);
	EXPECT_EQ(runic::outcomeBasisPoints(2220, 20, 2219, true), runic::Outcome::Resist);
	EXPECT_EQ(runic::outcomeBasisPoints(2220, 20, 2220, true), runic::Outcome::Apply);
	EXPECT_EQ(runic::outcomeBasisPoints(1020, 20, 1019, true), runic::Outcome::Reflect);
	EXPECT_EQ(runic::outcomeBasisPoints(1020, 20, 1020, true), runic::Outcome::Apply);
	for(int probability : {0, 20, 55, 100})
		for(int sample = 0; sample < 100; ++sample)
			EXPECT_EQ(runic::outcome(probability, 20, sample, true),
				runic::outcomeBasisPoints(probability * 100, 20, sample * 100, true));
}

TEST(RunicReflectionPolicyTest, CachedSampleKeepsItsOriginalUnitsWhenAuraChangesProbability)
{
	const spells::ResistanceSample precise{500, spells::ResistanceSample::Scale::BasisPoints};
	EXPECT_TRUE(precise.resists(2220));
	EXPECT_TRUE(precise.resists(1000));
	EXPECT_FALSE(precise.resists(500));
	EXPECT_EQ(precise.maximum(), 10000);
	const spells::ResistanceSample legacy{5, spells::ResistanceSample::Scale::Percent};
	EXPECT_EQ(legacy.basisPoints(), 500);
	EXPECT_TRUE(legacy.resists(1000));
	EXPECT_FALSE(legacy.resists(500));
	EXPECT_EQ(legacy.maximum(), 100);
}
