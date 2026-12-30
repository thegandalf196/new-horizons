/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../mock/BattleFake.h"
#include "../../lib/battle/NewHorizonsMagicalAbilityDamage.h"
#include "../../lib/battle/resistance/ResistanceMath.h"

// Fire that no spell delivers, on a plain unit and a context that only states
// its facts: under the Resistance rules the one Magic Resistance replaces the
// older reductions and is taken once, last before the cap. Needs no game data.

namespace
{
class AbilityFireFacts final : public newHorizonsMagicalAbilityDamage::FireDamageContext
{
public:
	std::optional<int32_t> magicResistance;
	int holdTheLine = 0;
	bool usesMultiplicativeMDR() const override { return true; }
	int holdTheLineReductionBasisPoints(const battle::Unit &) const override { return holdTheLine; }
	int perkReductionBasisPoints(const battle::Unit &) const override { return 0; }
	std::optional<int32_t> magicResistanceBasisPoints(const battle::Unit &) const override { return magicResistance; }
};

std::shared_ptr<Bonus> abilityFireBonus(BonusType type, int32_t value, BonusSubtypeID subtype = BonusSubtypeID())
{
	return std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, value, BonusSourceID(), subtype);
}
}

class ResistanceAbilityFireTest : public testing::Test
{
protected:
	testing::NiceMock<test::battleFakes::UnitFake> unit;
	AbilityFireFacts facts;

	void SetUp() override
	{
		unit.redirectBonusesToFake();
		unit.addNewBonus(abilityFireBonus(BonusType::STACK_HEALTH, 100));
		ASSERT_EQ(unit.getMaxHealth(), 100u);
	}

	int64_t fire(int64_t raw = 1000) const
	{
		return newHorizonsMagicalAbilityDamage::adjustFireDamage(facts, unit, raw);
	}
};

TEST_F(ResistanceAbilityFireTest, WithoutTheRulesTheOlderReductionsApplyAsBefore)
{
	facts.holdTheLine = 2000;
	unit.addNewBonus(abilityFireBonus(BonusType::SPELL_DAMAGE_REDUCTION, 50, BonusSubtypeID(SpellSchool::ANY)));
	EXPECT_EQ(fire(), 400);
}

TEST_F(ResistanceAbilityFireTest, UnderTheRulesTheOneMagicResistanceReplacesThemAndIsTakenOnce)
{
	facts.holdTheLine = 2000;
	unit.addNewBonus(abilityFireBonus(BonusType::SPELL_DAMAGE_REDUCTION, 50, BonusSubtypeID(SpellSchool::ANY)));
	facts.magicResistance = 3000;
	EXPECT_EQ(fire(), resistance::applyToDamage(1000, 3000));
	facts.magicResistance = 0;
	EXPECT_EQ(fire(), 1000);
}

TEST_F(ResistanceAbilityFireTest, FireImmunityStillStopsEverythingAndTheCapStillBounds)
{
	facts.magicResistance = 3000;
	unit.addNewBonus(abilityFireBonus(BonusType::DAMAGE_RECEIVED_CAP, 50));
	EXPECT_EQ(fire(), 50);
	// Resistance comes before the cap: 60 after it would be wrong.
	EXPECT_EQ(fire(60), resistance::applyToDamage(60, 3000));
	unit.addNewBonus(abilityFireBonus(BonusType::SPELL_SCHOOL_IMMUNITY, 1, BonusSubtypeID(SpellSchool::FIRE)));
	EXPECT_EQ(fire(), 0);
}

TEST_F(ResistanceAbilityFireTest, AVulnerabilityIsAppliedBeforeTheResistance)
{
	facts.magicResistance = 5000;
	unit.addNewBonus(abilityFireBonus(BonusType::MORE_DAMAGE_FROM_SPELL, 100));
	EXPECT_EQ(fire(), 1000);
}
