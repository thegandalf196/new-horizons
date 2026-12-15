/*
 * DispelTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../OriginalDataRequirement.h"

#include "EffectFixture.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/spells/CSpell.h"

namespace test
{
using namespace ::spells;
using namespace ::spells::effects;
using namespace ::testing;

class DispelFixture : public Test, public EffectFixture
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }
	// Real game spell IDs so SpellID::encode() round-trips through LIBRARY correctly.
	const SpellID positiveID  = SpellID::BLESS;
	const SpellID negativeID  = SpellID::CURSE;
	const SpellID neutralID   = SpellID::REMOVE_OBSTACLE;
	const SpellID persistentID = SpellID::DISRUPTING_RAY;
	const SpellID adventureID = SpellID(SpellID::decode("core:townPortal"));
	const SpellID currentID   = SpellID::DISPEL;

	StrictMock<SpellMock> currentSpell;

	DispelFixture()
		: EffectFixture("core:dispel")
	{
	}

protected:
	void SetUp() override
	{
		EffectFixture::setUp();
		// The native filter looks up the source spell in the installed registry.
		// The current cast still comes from the mechanics mock.
		ASSERT_NE(positiveID.toSpell(), nullptr);
		ASSERT_TRUE(positiveID.toSpell()->isPositive());
		ASSERT_NE(negativeID.toSpell(), nullptr);
		ASSERT_TRUE(negativeID.toSpell()->isNegative());
		// The native filter always reads the current spell key, even when the
		// bonus list is empty, so set this up once for all tests in the fixture.
		EXPECT_CALL(mechanicsMock, getSpell()).Times(AnyNumber()).WillRepeatedly(Return(&currentSpell));
		EXPECT_CALL(mechanicsMock, getSpellId()).WillRepeatedly(Return(currentID));
		EXPECT_CALL(currentSpell, getJsonKey()).Times(AnyNumber())
			.WillRepeatedly(Return(SpellID::encode(currentID.getNum())));
		EXPECT_CALL(mechanicsMock, isSelectiveDispel()).Times(AnyNumber()).WillRepeatedly(Return(false));
	}
};

class DispelTest : public DispelFixture
{
protected:
	void SetUp() override
	{
		DispelFixture::SetUp();
		// The nonselective cases use allied units. Preserve their explicit
		// one-argument expectations for target selection independently.
		EXPECT_CALL(mechanicsMock, ownerMatches(_, Eq(true))).WillRepeatedly(Return(true));
	}
};

TEST_F(DispelTest, ApplicableToAliveUnitWithTimedEffect)
{
	{
		JsonNode config;
		config["dispelNegative"].Bool() = true;
		EffectFixture::setupEffect(config);
	}

	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(negativeID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).WillOnce(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).WillOnce(Return(false));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_TRUE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, IgnoresOwnEffects)
{
	{
		JsonNode config;
		config["dispelPositive"].Bool() = true;
		config["dispelNegative"].Bool() = true;
		config["dispelNeutral"].Bool() = true;
		EffectFixture::setupEffect(config);
	}
	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	// Bonus from the currently-cast spell — must be excluded by the filter.
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(currentID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, IgnoresPersistentEffects)
{
	{
		JsonNode config;
		config["dispelPositive"].Bool() = true;
		config["dispelNegative"].Bool() = true;
		config["dispelNeutral"].Bool() = true;
		EffectFixture::setupEffect(config);
	}
	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	ASSERT_NE(persistentID.toSpell(), nullptr);
	ASSERT_TRUE(persistentID.toSpell()->isPersistent());
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(persistentID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, NotApplicableToUnitWithNoTimedEffect)
{
	EffectFixture::setupEffect(JsonNode());
	auto & unit = unitsFake.add(BattleSide::ATTACKER);

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, NotApplicableToDeadUnit)
{
	EffectFixture::setupEffect(JsonNode());
	auto & unit = unitsFake.add(BattleSide::ATTACKER);

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, IgnoresAdventureSpellEffects)
{
	{
		JsonNode config;
		config["dispelPositive"].Bool() = true;
		config["dispelNegative"].Bool() = true;
		config["dispelNeutral"].Bool() = true;
		EffectFixture::setupEffect(config);
	}
	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	ASSERT_NE(adventureID.toSpell(), nullptr);
	ASSERT_TRUE(adventureID.toSpell()->isAdventure());
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(adventureID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, IgnoresNonSpellEffectSourceBonuses)
{
	{
		JsonNode config;
		config["dispelPositive"].Bool() = true;
		config["dispelNegative"].Bool() = true;
		config["dispelNeutral"].Bool() = true;
		EffectFixture::setupEffect(config);
	}
	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::CREATURE_ABILITY, 1, BonusSourceID()));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, ApplicableToUnitWithPositiveEffect)
{
	{
		JsonNode config;
		config["dispelPositive"].Bool() = true;
		EffectFixture::setupEffect(config);
	}

	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(positiveID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).WillOnce(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).WillOnce(Return(false));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_TRUE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, ApplicableToUnitWithNeutralEffect)
{
	{
		JsonNode config;
		config["dispelNeutral"].Bool() = true;
		EffectFixture::setupEffect(config);
	}

	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	ASSERT_NE(neutralID.toSpell(), nullptr);
	ASSERT_TRUE(neutralID.toSpell()->isNeutral());
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(neutralID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).WillOnce(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).WillOnce(Return(false));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_TRUE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, NotApplicableWhenDispelNegativeAndOnlyPositiveEffect)
{
	{
		JsonNode config;
		config["dispelNegative"].Bool() = true;
		EffectFixture::setupEffect(config);
	}

	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(positiveID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

TEST_F(DispelTest, NotApplicableWhenDispelPositiveAndOnlyNegativeEffect)
{
	{
		JsonNode config;
		config["dispelPositive"].Bool() = true;
		EffectFixture::setupEffect(config);
	}

	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(negativeID)));

	EXPECT_CALL(unit, isValidTarget(Eq(false))).Times(AtMost(1)).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, isSmart()).Times(AtMost(1)).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit))).Times(AtMost(1)).WillRepeatedly(Return(true));

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
}

class DispelApplyTest : public DispelFixture
{
public:
	std::array<std::vector<Bonus>, 2> expectedBonus;
	std::array<std::vector<Bonus>, 2> actualBonus;
};

TEST_F(DispelApplyTest, RemovesEffects)
{
	{
		JsonNode config;
		config["dispelPositive"].Bool() = true;
		config["dispelNegative"].Bool() = true;
		config["dispelNeutral"].Bool() = true;
		EffectFixture::setupEffect(config);
	}

	const std::array<uint32_t, 2> unitIds = {567, 765};

	auto & unit0 = unitsFake.add(BattleSide::ATTACKER);
	EXPECT_CALL(unit0, unitId()).Times(AtLeast(1)).WillRepeatedly(Return(unitIds[0]));
	EXPECT_CALL(unit0, isValidTarget(Eq(false))).WillRepeatedly(Return(true));

	auto & unit1 = unitsFake.add(BattleSide::ATTACKER);
	EXPECT_CALL(unit1, unitId()).Times(AtLeast(1)).WillRepeatedly(Return(unitIds[1]));
	EXPECT_CALL(unit1, isValidTarget(Eq(false))).WillRepeatedly(Return(true));

	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(negativeID));
		expectedBonus[0].emplace_back(*bonus);
		unit0.addNewBonus(bonus);

		bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 1, BonusSourceID(negativeID));
		expectedBonus[0].emplace_back(*bonus);
		unit0.addNewBonus(bonus);

		bonus = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::GENERAL_ATTACK_REDUCTION, BonusSource::SPELL_EFFECT, 3, BonusSourceID(negativeID));
		expectedBonus[0].emplace_back(*bonus);
		unit0.addNewBonus(bonus);

		bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 5, BonusSourceID(positiveID));
		expectedBonus[1].emplace_back(*bonus);
		unit1.addNewBonus(bonus);

		bonus = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::GENERAL_ATTACK_REDUCTION, BonusSource::SPELL_EFFECT, 3, BonusSourceID(positiveID));
		expectedBonus[1].emplace_back(*bonus);
		unit1.addNewBonus(bonus);
	}

	EXPECT_CALL(*battleFake, removeUnitBonus(Eq(unitIds[0]),_)).WillOnce(SaveArg<1>(&actualBonus[0]));
	EXPECT_CALL(*battleFake, removeUnitBonus(Eq(unitIds[1]),_)).WillOnce(SaveArg<1>(&actualBonus[1]));

	// Friendly targets cannot trigger the opposing Sylvan preservation check.
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit0), Eq(true))).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit1), Eq(true))).WillRepeatedly(Return(true));
	EXPECT_CALL(serverMock, apply(Matcher<SetStackEffect &>(_))).Times(2);
	EXPECT_CALL(serverMock, describeChanges()).Times(AnyNumber()).WillRepeatedly(Return(false));

	unitsFake.setDefaultBonusExpectations();
	setupDefaultRNG();

	Target target;
	target.emplace_back(&unit0, BattleHex());
	target.emplace_back(&unit1, BattleHex());

	subject->apply(&serverMock, &mechanicsMock, target);

	EXPECT_THAT(actualBonus[0], UnorderedElementsAreArray(expectedBonus[0]));
	EXPECT_THAT(actualBonus[1], UnorderedElementsAreArray(expectedBonus[1]));
}

TEST_F(DispelApplyTest, SelectiveFriendlyDispelRemovesOnlyHostileEffects)
{
	JsonNode config;
	config["dispelPositive"].Bool() = true;
	config["dispelNegative"].Bool() = true;
	config["dispelNeutral"].Bool() = true;
	EffectFixture::setupEffect(config);

	constexpr uint32_t unitId = 567;
	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	EXPECT_CALL(unit, unitId()).Times(AtLeast(1)).WillRepeatedly(Return(unitId));
	EXPECT_CALL(unit, isValidTarget(Eq(false))).WillRepeatedly(Return(true));
	const auto positive = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::STACKS_SPEED,
		BonusSource::SPELL_EFFECT, 2, BonusSourceID(positiveID));
	const auto negative = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::STACKS_SPEED,
		BonusSource::SPELL_EFFECT, -2, BonusSourceID(negativeID));
	unit.addNewBonus(positive);
	unit.addNewBonus(negative);

	std::vector<Bonus> removed;
	EXPECT_CALL(mechanicsMock, isSelectiveDispel()).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit), Eq(true))).WillRepeatedly(Return(true));
	EXPECT_CALL(*battleFake, removeUnitBonus(Eq(unitId), _)).WillOnce(SaveArg<1>(&removed));
	EXPECT_CALL(serverMock, apply(Matcher<SetStackEffect &>(_))).Times(1);
	EXPECT_CALL(serverMock, describeChanges()).Times(AnyNumber()).WillRepeatedly(Return(false));
	unitsFake.setDefaultBonusExpectations();
	setupDefaultRNG();

	Target target;
	target.emplace_back(&unit, BattleHex());
	subject->apply(&serverMock, &mechanicsMock, target);

	ASSERT_EQ(removed.size(), 1u);
	EXPECT_EQ(removed.front(), *negative);
}

TEST_F(DispelApplyTest, SelectiveEnemyDispelRemovesOnlyBeneficialEffects)
{
	JsonNode config;
	config["dispelPositive"].Bool() = true;
	config["dispelNegative"].Bool() = true;
	config["dispelNeutral"].Bool() = true;
	EffectFixture::setupEffect(config);

	constexpr uint32_t unitId = 765;
	auto & unit = unitsFake.add(BattleSide::DEFENDER);
	EXPECT_CALL(unit, unitSide()).WillRepeatedly(Return(BattleSide::DEFENDER));
	EXPECT_CALL(unit, getPosition()).WillRepeatedly(Return(BattleHex(10, 4)));
	EXPECT_CALL(unit, alive()).WillRepeatedly(Return(true));
	EXPECT_CALL(unit, doubleWide()).WillRepeatedly(Return(false));
	EXPECT_CALL(*battleFake, getUnitsIf(_)).Times(AnyNumber());
	EXPECT_CALL(unit, unitId()).Times(AtLeast(1)).WillRepeatedly(Return(unitId));
	EXPECT_CALL(unit, isValidTarget(Eq(false))).WillRepeatedly(Return(true));
	const auto positive = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::STACKS_SPEED,
		BonusSource::SPELL_EFFECT, 2, BonusSourceID(positiveID));
	const auto negative = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::STACKS_SPEED,
		BonusSource::SPELL_EFFECT, -2, BonusSourceID(negativeID));
	unit.addNewBonus(positive);
	unit.addNewBonus(negative);

	std::vector<Bonus> removed;
	EXPECT_CALL(mechanicsMock, isSelectiveDispel()).WillRepeatedly(Return(true));
	EXPECT_CALL(mechanicsMock, ownerMatches(Eq(&unit), Eq(true))).WillRepeatedly(Return(false));
	EXPECT_CALL(*battleFake, removeUnitBonus(Eq(unitId), _)).WillOnce(SaveArg<1>(&removed));
	EXPECT_CALL(serverMock, apply(Matcher<SetStackEffect &>(_))).Times(1);
	EXPECT_CALL(serverMock, describeChanges()).Times(AnyNumber()).WillRepeatedly(Return(false));
	unitsFake.setDefaultBonusExpectations();
	setupDefaultRNG();

	Target target;
	target.emplace_back(&unit, BattleHex());
	subject->apply(&serverMock, &mechanicsMock, target);

	ASSERT_EQ(removed.size(), 1u);
	EXPECT_EQ(removed.front(), *positive);
}

}
