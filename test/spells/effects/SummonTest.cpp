/*
 * SummonTest.cpp, part of VCMI engine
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

#include <vstd/RNG.h>

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/battle/Unit.h"
#include "../../../lib/json/JsonNode.h"

namespace test::summonTest
{
using namespace ::spells;
using namespace ::spells::effects;
using namespace ::testing;

static const CreatureID creature1(CreatureID::AIR_ELEMENTAL);
static const CreatureID creature2(CreatureID::FIRE_ELEMENTAL);
static const int summonSpellPower = 100; // enough to summon at least 1 unit

class PhantomUnitCasterFake final : public battleFakes::UnitFake
{
public:
	int64_t getPhantomInitialIntegrity() const override
	{
		return 1;
	}
};

class SummonTest : public TestWithParam<::testing::tuple<CreatureID, bool, bool>>, public EffectFixture
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }
	CreatureID toSummon;
	CreatureID otherSummoned;
	bool exclusive;
	bool summonSameUnit;

	const battle::Unit * otherSummonedUnit;
	StrictMock<CreatureMock> otherSummonedType;

	SummonTest()
		: EffectFixture("core:summon"),
		otherSummonedUnit(nullptr)
	{
	}

	void addOtherSummoned(bool expectAlive)
	{
		auto & unit = unitsFake.add(BattleSide::ATTACKER);

		EXPECT_CALL(unit, unitOwner()).WillRepeatedly(Return(PlayerColor(5)));
		EXPECT_CALL(unit, isClone()).WillRepeatedly(Return(false));
		EXPECT_CALL(unit, creatureId()).WillRepeatedly(Return(otherSummoned));
		EXPECT_CALL(unit, isValidTarget(Eq(false))).WillRepeatedly(Return(true));
		EXPECT_CALL(unit, getPosition()).WillRepeatedly(Return(BattleHex(5,5)));
		EXPECT_CALL(unit, doubleWide()).WillRepeatedly(Return(false));
		EXPECT_CALL(unit, unitSide()).Times(AnyNumber());
		EXPECT_CALL(unit, unitSlot()).WillRepeatedly(Return(SlotID::SUMMONED_SLOT_PLACEHOLDER));

		if(expectAlive)
			EXPECT_CALL(unit, alive()).WillRepeatedly(Return(true));
		else
			EXPECT_CALL(unit, alive()).Times(0);

		otherSummonedUnit = &unit;
	}

protected:
	void SetUp() override
	{
		EffectFixture::setUp();
		EXPECT_CALL(mechanicsMock, getSpellId()).WillRepeatedly(Return(SpellID(SpellID::SUMMON_AIR_ELEMENTAL)));
		EXPECT_CALL(mechanicsMock, getUnitCaster()).Times(AnyNumber()).WillRepeatedly(Return(nullptr));

		otherSummoned = ::testing::get<0>(GetParam());
		exclusive = ::testing::get<1>(GetParam());
		summonSameUnit = ::testing::get<2>(GetParam());

		toSummon = creature1;

		JsonNode options;
		options["id"].String() = "core:airElemental";
		options["exclusive"].Bool() = exclusive;
		options["summonSameUnit"].Bool() = summonSameUnit;

		EffectFixture::setupEffect(options);
	}
};

TEST_P(SummonTest, Applicable)
{
	const bool expectedApplicable = !exclusive || otherSummoned == CreatureID() || otherSummoned == toSummon;

	if(otherSummoned != CreatureID())
		addOtherSummoned(false);

	if(otherSummoned != CreatureID() && !expectedApplicable)
		EXPECT_CALL(problemMock, add(_));

	if(exclusive)
		EXPECT_CALL(*battleFake, getUnitsIf(_)).Times(AtLeast(1));
	else
		EXPECT_CALL(*battleFake, getUnitsIf(_)).Times(0);

	if (otherSummoned != toSummon)
	{
		EXPECT_CALL(creatureServiceMock, getById(otherSummoned)).WillRepeatedly(Return(&otherSummonedType));
		EXPECT_CALL(creatureServiceMock, getByIndex(otherSummoned.getNum())).WillRepeatedly(Return(&otherSummonedType));
		EXPECT_CALL(creatureServiceMock, getByName("core:fireElemental")).WillRepeatedly(Return(&otherSummonedType));
		EXPECT_CALL(otherSummonedType, getJsonKey()).WillRepeatedly(Return("core:fireElemental"));
	}

	EXPECT_CALL(creatureServiceMock, getByName("core:airElemental")).WillRepeatedly(Return(&creatureStub));
	EXPECT_CALL(creatureStub, getId()).WillRepeatedly(Return(toSummon));
	EXPECT_CALL(creatureStub, getJsonKey()).WillRepeatedly(Return("core:airElemental"));
	EXPECT_CALL(creatureStub, isDoubleWide()).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, getCasterColor()).WillRepeatedly(Return(PlayerColor(5)));
	EXPECT_CALL(mechanicsMock, getEffectPower()).WillRepeatedly(Return(summonSpellPower));
	EXPECT_CALL(mechanicsMock, calculateRawEffectValue(0, summonSpellPower)).WillRepeatedly(Return(summonSpellPower));
	EXPECT_CALL(mechanicsMock, applySpecificSpellBonus(summonSpellPower)).WillRepeatedly(Return(summonSpellPower));

	EXPECT_EQ(expectedApplicable, subject->applicableGeneral(problemMock, &mechanicsMock));
}

TEST_P(SummonTest, Transform)
{
	if(otherSummoned != CreatureID())
		addOtherSummoned(true);

	battleFake->setupEmptyBattlefield();
	EXPECT_CALL(*battleFake, getUnitsIf(_)).Times(AtLeast(1));

	EXPECT_CALL(creatureServiceMock, getByName(_)).WillRepeatedly(Return(&creatureStub));
	EXPECT_CALL(creatureStub, getId()).WillRepeatedly(Return(toSummon));
	EXPECT_CALL(creatureStub, getJsonKey()).WillRepeatedly(Return("core:airElemental"));
	EXPECT_CALL(creatureStub, isDoubleWide()).WillRepeatedly(Return(false));
	EXPECT_CALL(mechanicsMock, getCasterColor()).WillRepeatedly(Return(PlayerColor(5)));
	EXPECT_CALL(mechanicsMock, getEffectPower()).WillRepeatedly(Return(summonSpellPower));
	EXPECT_CALL(mechanicsMock, calculateRawEffectValue(0, summonSpellPower)).WillRepeatedly(Return(summonSpellPower));
	EXPECT_CALL(mechanicsMock, applySpecificSpellBonus(summonSpellPower)).WillRepeatedly(Return(summonSpellPower));

	Target transformed = subject->transformTarget(&mechanicsMock, Target(), Target());

	Target expected;

	if(otherSummoned == toSummon && summonSameUnit)
	{
		expected.emplace_back(otherSummonedUnit);
	}
	else
	{
		expected.emplace_back(BattleHex(1));
	}

	EXPECT_THAT(transformed, ContainerEq(expected));
}

TEST_P(SummonTest, PhantomUnitCasterCannotGenerateOrPreviewSummonedCreatures)
{
	PhantomUnitCasterFake caster;
	EXPECT_CALL(mechanicsMock, getUnitCaster()).Times(AnyNumber()).WillRepeatedly(Return(&caster));
	EXPECT_CALL(mechanicsMock, adaptGenericProblem(Ref(problemMock))).Times(AtLeast(1)).WillRepeatedly(Return(false));

	EXPECT_FALSE(subject->applicableGeneral(problemMock, &mechanicsMock));

	Target target;
	target.emplace_back(BattleHex(1));
	EXPECT_FALSE(subject->applicableTarget(problemMock, &mechanicsMock, target));
	EXPECT_TRUE(subject->transformTarget(&mechanicsMock, target, target).empty());
	EXPECT_TRUE(subject->filterTarget(&mechanicsMock, target).empty());

	const auto preview = subject->getHealthChange(&mechanicsMock, target);
	EXPECT_EQ(preview.hpDelta, 0);
	EXPECT_EQ(preview.unitsDelta, 0);

	// Direct application is guarded independently of the applicability path.
	subject->apply(&serverMock, &mechanicsMock, target);
}

INSTANTIATE_TEST_SUITE_P
(
	ByConfig,
	SummonTest,
	Combine
	(
		Values(CreatureID(), creature1, creature2),
		Values(false, true),
		Values(false, true)
	)
);

// Exercise the retained Lua effect directly; this does not grant hero roster access.
class SummonProductMechanics : public MechanicsMock
{
public:
	int32_t getEffectPowerDivisor() const override { return 10; }
	int32_t getSpellPowerCoefficientBasisPoints() const override { return 10000; }
};

class SummonProductTest : public Test, public EffectFixture
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }
	SummonProductTest() : EffectFixture("core:summon") {}
protected:
	void SetUp() override
	{
		EffectFixture::setUp();
		JsonNode options;
		options["id"].String() = "core:airElemental";
		options["permanent"].Bool() = true;
		EffectFixture::setupEffect(options);
	}
};

TEST_F(SummonProductTest, LuaEffectMultipliesPowerBeforeDivision)
{
	StrictMock<SummonProductMechanics> scaled;
	scaled.casterSide = BattleSide::ATTACKER;
	EXPECT_CALL(scaled, battle()).WillRepeatedly(Return(battleFake.get()));
	EXPECT_CALL(scaled, getUnitCaster()).WillRepeatedly(Return(nullptr));
	EXPECT_CALL(scaled, getHeroCaster()).WillRepeatedly(Return(nullptr));
	EXPECT_CALL(scaled, getSpellId()).WillRepeatedly(Return(SpellID(SpellID::SUMMON_AIR_ELEMENTAL)));
	EXPECT_CALL(scaled, getEffectPower()).WillOnce(Return(43));
	EXPECT_CALL(scaled, calculateRawEffectValue(0, 43)).WillOnce(Return(172));
	EXPECT_CALL(scaled, applySpecificSpellBonus(17)).WillOnce(Return(17));
	EXPECT_CALL(creatureServiceMock, getByName("core:airElemental")).WillRepeatedly(Return(&creatureStub));
	EXPECT_CALL(creatureServiceMock, getById(creature1)).WillRepeatedly(Return(&creatureStub));
	EXPECT_CALL(creatureServiceMock, getByIndex(creature1.getNum())).WillRepeatedly(Return(&creatureStub));
	EXPECT_CALL(creatureStub, getId()).WillRepeatedly(Return(creature1));
	EXPECT_CALL(creatureStub, getJsonKey()).WillRepeatedly(Return("core:airElemental"));
	EXPECT_CALL(*battleFake, nextUnitId()).WillOnce(Return(42));
	::battle::UnitInfo added;
	EXPECT_CALL(*battleFake, addUnit(42, _)).WillOnce(Invoke([&](uint32_t id, const JsonNode & data)
	{
		added.load(id, data);
	}));
	EXPECT_CALL(serverMock, apply(Matcher<BattleUnitsChanged &>(_))).Times(1);
	Target target{::battle::Destination(BattleHex(5, 5))};
	subject->apply(&serverMock, &scaled, target);
	EXPECT_EQ(added.count, 17); // floor(43 * 4 / 10), rather than floor(43 / 10) * 4.
	EXPECT_EQ(added.type, creature1);
	EXPECT_EQ(added.position, BattleHex(5, 5));
}

class SummonApplyTest : public TestWithParam<::testing::tuple<bool, bool>>, public EffectFixture
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }
	const CreatureID toSummon = CreatureID::AIR_ELEMENTAL;
	bool permanent = false;
	bool summonByHealth = false;

	const uint32_t unitId = 42;
	const int32_t unitAmount = 123;
	// Native summon resolves this type through the installed creature provider.
	const int32_t unitHealth = toSummon.toCreature()->getMaxHealth();
	const int64_t unitTotalHealth = unitAmount * unitHealth;

	const BattleHex unitPosition = BattleHex(5,5);

	std::shared_ptr<::battle::UnitInfo> unitAddInfo;
	std::shared_ptr<battleFakes::UnitFake> acquired;

	StrictMock<CreatureMock> toSummonType;

	SummonApplyTest()
		: EffectFixture("core:summon")
	{
	}

	void setDefaultExpectations()
	{
		EXPECT_CALL(mechanicsMock, creatures()).Times(AnyNumber());
		EXPECT_CALL(creatureServiceMock, getById(Eq(toSummon))).WillRepeatedly(Return(&toSummonType));
		EXPECT_CALL(creatureServiceMock, getByIndex(Eq(toSummon.getNum()))).WillRepeatedly(Return(&toSummonType));
		EXPECT_CALL(creatureServiceMock, getByName(_)).WillRepeatedly(Return(&toSummonType));
		EXPECT_CALL(toSummonType, getId()).WillRepeatedly(Return(toSummon));
		EXPECT_CALL(toSummonType, getMaxHealth()).WillRepeatedly(Return(unitHealth));
		EXPECT_CALL(toSummonType, getJsonKey()).WillRepeatedly(Return("core:airElemental"));

		expectAmountCalculation();
	}

	void expectAmountCalculation()
	{
		InSequence local;
		EXPECT_CALL(mechanicsMock, getEffectPower()).WillOnce(Return(38));
		EXPECT_CALL(mechanicsMock, calculateRawEffectValue(Eq(0), Eq(38))).WillOnce(Return(567));

		if(summonByHealth)
		{
			EXPECT_CALL(mechanicsMock, applySpecificSpellBonus(Eq(567))).WillOnce(Return(unitTotalHealth));
		}
		else
		{
			EXPECT_CALL(mechanicsMock, applySpecificSpellBonus(Eq(567))).WillOnce(Return(unitAmount));
		}
	}

    void onUnitAdded(uint32_t id, const JsonNode & data)
	{
		unitAddInfo->load(id, data);
	}

protected:
	void SetUp() override
	{
		EffectFixture::setUp();
		EXPECT_CALL(mechanicsMock, getSpellId()).WillRepeatedly(Return(SpellID(SpellID::SUMMON_AIR_ELEMENTAL)));
		EXPECT_CALL(mechanicsMock, getUnitCaster()).Times(AnyNumber()).WillRepeatedly(Return(nullptr));

		permanent = ::testing::get<0>(GetParam());
		summonByHealth = ::testing::get<1>(GetParam());

		JsonNode options;
		options["id"].String() = "core:airElemental";
		options["permanent"].Bool() = permanent;
		options["summonByHealth"].Bool() = summonByHealth;

		EffectFixture::setupEffect(options);

		unitAddInfo = std::make_shared<::battle::UnitInfo>();
	}

	void TearDown() override
	{
		acquired.reset();
		unitAddInfo.reset();
	}
};

TEST_P(SummonApplyTest, SpawnsNewUnit)
{
	auto & caster = unitsFake.add(BattleSide::ATTACKER);
	EXPECT_CALL(mechanicsMock, getUnitCaster()).Times(AnyNumber()).WillRepeatedly(Return(&caster));

	setDefaultExpectations();

	EXPECT_CALL(*battleFake, nextUnitId()).WillOnce(Return(unitId));
	EXPECT_CALL(*battleFake, addUnit(Eq(unitId), _)).WillOnce(Invoke(this, &SummonApplyTest::onUnitAdded));
	EXPECT_CALL(serverMock, apply(Matcher<BattleUnitsChanged &>(_))).Times(1);

	Target target;
	target.emplace_back(unitPosition);

	subject->apply(&serverMock, &mechanicsMock, target);

	EXPECT_EQ(unitAddInfo->count, unitAmount);
	EXPECT_EQ(unitAddInfo->id, unitId);
	EXPECT_EQ(unitAddInfo->position, unitPosition);
	EXPECT_EQ(unitAddInfo->side, mechanicsMock.casterSide);
	EXPECT_EQ(unitAddInfo->summoned, !permanent);
	EXPECT_EQ(unitAddInfo->type, toSummon);
}

TEST_P(SummonApplyTest, UpdatesOldUnit)
{
	setDefaultExpectations();

	acquired = std::make_shared<battleFakes::UnitFake>();
	acquired->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACK_HEALTH, BonusSource::CREATURE_ABILITY, unitHealth, BonusSourceID()));
	acquired->redirectBonusesToFake();
	acquired->expectAnyBonusSystemCall();

	auto & unit = unitsFake.add(BattleSide::ATTACKER);
	unit.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACK_HEALTH, BonusSource::CREATURE_ABILITY, unitHealth, BonusSourceID()));

	{
		EXPECT_CALL(unit, acquire()).WillOnce(Return(acquired));
		EXPECT_CALL(*acquired, heal(Eq(unitTotalHealth), Eq(EHealLevel::OVERHEAL), Eq(permanent ? EHealPower::PERMANENT : EHealPower::ONE_BATTLE)));
		EXPECT_CALL(*acquired, save());
		EXPECT_CALL(*battleFake, updateUnit(Eq(unitId), _, _));
	}

	EXPECT_CALL(unit, unitId()).WillOnce(Return(unitId));

	EXPECT_CALL(serverMock, apply(Matcher<BattleUnitsChanged &>(_))).Times(1);

	unitsFake.setDefaultBonusExpectations();

	Target target;
	target.emplace_back(&unit, BattleHex());

	subject->apply(&serverMock, &mechanicsMock, target);
}

INSTANTIATE_TEST_SUITE_P
(
	ByConfig,
	SummonApplyTest,
	Combine
	(
		Values(false, true),
		Values(false, true)
	)
);

}
