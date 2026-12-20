/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/entities/hero/NewHorizonsZubinSpellcraft.h"
#include "../../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/CSpell.h"
namespace
{
class ZubinSpellcraftTest : public CastleSpecialtyTest {};
}
TEST_F(ZubinSpellcraftTest, RetainedPowerGrowthPreservesHalfPercentStepsAndCap)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:zubin", 1, false));
	EXPECT_EQ(newHorizonsHeroes::zubinFireballPowerPermille(attackerSideHero), 150);
	attackerSideHero->level = 2;
	EXPECT_EQ(newHorizonsHeroes::zubinFireballPowerPermille(attackerSideHero), 165);
	attackerSideHero->level = 20;
	EXPECT_EQ(newHorizonsHeroes::zubinFireballPowerPermille(attackerSideHero), 435);
	attackerSideHero->level = 21;
	EXPECT_EQ(newHorizonsHeroes::zubinFireballPowerPermille(attackerSideHero), 450);
	attackerSideHero->level = 50;
	EXPECT_EQ(newHorizonsHeroes::zubinFireballPowerPermille(attackerSideHero), 450);
}
TEST_F(ZubinSpellcraftTest, ExactComponentSnapshotExcludesFixedTermsAndOtherSpells)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:zubin", 2, false));
	const auto context = newHorizonsHeroes::captureSpellcraftContext(
		attackerSideHero->getMagicRules(), attackerSideHero, SpellID::FIREBALL, true);
	ASSERT_TRUE(context.factors);
	EXPECT_EQ(context.factors->scope, newHorizonsHeroes::SpellcraftSpecialtyScope::DAMAGE);
	EXPECT_EQ(context.factors->ordinaryEfficiencyPercent, 100);
	EXPECT_EQ(context.factors->enhancedEfficiencyBasisPoints, 11650);
	EXPECT_EQ(newHorizonsHeroes::composeSpellcraftCoefficient(*context.factors,
		newHorizonsHeroes::SpellcraftComponent::NUMERICAL, 0), context.factors->schoolPercent * 100);
	EXPECT_FALSE(newHorizonsHeroes::captureSpellcraftContext(
		attackerSideHero->getMagicRules(), attackerSideHero, SpellID::ICE_BOLT, true).factors);
	EXPECT_FALSE(newHorizonsHeroes::captureSpellcraftContext(
		attackerSideHero->getMagicRules(), attackerSideHero, SpellID::FIREBALL, false).factors);
	EXPECT_TRUE(newHorizonsHeroes::strongholdSpecialtyRetiresHistorical(*attackerSideHero));
}
TEST_F(ZubinSpellcraftTest, HistoricalCaptureKeepsPreviousGenericSpecialty)
{
	stripped = {"fireballPower"};
	ASSERT_NO_FATAL_FAILURE(specialist("core:zubin", 20, false));
	EXPECT_EQ(newHorizonsHeroes::zubinFireballPowerPermille(attackerSideHero), 0);
	EXPECT_FALSE(newHorizonsHeroes::captureSpellcraftContext(
		attackerSideHero->getMagicRules(), attackerSideHero, SpellID::FIREBALL, true).factors);
	EXPECT_FALSE(newHorizonsHeroes::strongholdSpecialtyRetiresHistorical(*attackerSideHero));
}
