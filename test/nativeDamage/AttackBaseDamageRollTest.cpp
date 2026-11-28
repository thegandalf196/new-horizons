/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/mock_battle_Unit.h"
#include "../mock/mock_BonusBearer.h"
#include "../mock/mock_vstd_RNG.h"
#include "../../lib/battle/AttackBaseDamageRoll.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/combatScripts/NativeDamageFacts.h"
#include "../../lib/combatScripts/IDamageCalculatorScript.h"
#include <stdexcept>

using namespace testing;
namespace
{
class RollUnit : public UnitMock
{
	BonusBearerMock bonuses;
public:
	int count = 12;
	uint32_t id = 7;
	RollUnit()
	{
		ON_CALL(*this, getAllBonuses(_, _)).WillByDefault(Invoke(&bonuses, &BonusBearerMock::getAllBonuses));
		ON_CALL(*this, getTreeVersion()).WillByDefault(Invoke(&bonuses, &BonusBearerMock::getTreeVersion));
		ON_CALL(*this, getCount()).WillByDefault(Invoke([this] { return count; }));
		ON_CALL(*this, unitId()).WillByDefault(Invoke([this] { return id; }));
	}
};
class RollCallback final : public CBattleInfoCallback
{
	BattleInfo state{nullptr};
public:
	DamageRange range{10, 20};
	const IBattleInfo * getBattle() const override { return &state; }
	std::optional<PlayerColor> getPlayerID() const override { return std::nullopt; }
	DamageRange battleAttackBaseDamageRange(const BattleAttackInfo &) const override { return range; }
};

nativeDamage::Facts rollFacts()
{
	nativeDamage::Facts facts;
	facts.attacker.minDamage = 20;
	facts.attacker.maxDamage = 40;
	facts.attacker.count = 10;
	facts.attacker.bonuses.set(static_cast<size_t>(BonusType::ALWAYS_MAXIMUM_DAMAGE));
	facts.attacker.values[static_cast<size_t>(BonusType::ALWAYS_MAXIMUM_DAMAGE)] = 1;
	facts.defender.count = 1000;
	facts.defender.firstHealth = facts.defender.maxHealth = 10;
	return facts;
}
}

TEST(AttackBaseDamageRoll, SamplerRetainsNativeDrawCountAndMeanForEachStackSize)
{
	for(const int count : {1, 3, 10, 12})
	{
		NiceMock<RollUnit> source, target;
		source.count = count;
		RollCallback callback;
		StrictMock<vstd::RNGMock> rng;
		EXPECT_CALL(rng, nextInt64(10, 20)).Times(std::min(10, count)).WillRepeatedly(Return(17));
		const auto roll = sampleAttackBaseDamageRoll(callback, BattleAttackInfo(&source, &target, 0, true), rng);
		EXPECT_EQ(roll.attackerId, source.id);
		EXPECT_EQ(roll.attackerCount, count);
		EXPECT_EQ(roll.damage, 17);
		EXPECT_EQ(roll.range.min, 10);
		EXPECT_EQ(roll.range.max, 20);
	}
}
TEST(AttackBaseDamageRoll, FixedBaseConsumesNoRandomDraw)
{
	NiceMock<RollUnit> source, target;
	RollCallback callback;
	callback.range = {17, 17};
	StrictMock<vstd::RNGMock> rng;
	EXPECT_EQ(sampleAttackBaseDamageRoll(callback, BattleAttackInfo(&source, &target, 0, true), rng).damage, 17);
}
TEST(AttackBaseDamageRoll, RepeatedSamplingAndEmptyAttackersAreRejectedBeforeRng)
{
	NiceMock<RollUnit> source, target;
	RollCallback callback;
	StrictMock<vstd::RNGMock> rng;
	BattleAttackInfo attack(&source, &target, 0, true);
	attack.sampledBaseDamage = 17;
	EXPECT_THROW(sampleAttackBaseDamageRoll(callback, attack, rng), std::invalid_argument);
	attack.sampledBaseDamage = -1;
	source.count = 0;
	EXPECT_THROW(sampleAttackBaseDamageRoll(callback, attack, rng), std::invalid_argument);
}
TEST(AttackBaseDamageRoll, BindingRejectsStaleCountAndForeignActorWithoutMutation)
{
	NiceMock<RollUnit> source, target;
	target.id = 8;
	BattleAttackInfo attack(&source, &target, 0, true);
	AttackBaseDamageRoll roll{source.id, source.count, {10, 20}, 17};
	++source.count;
	EXPECT_FALSE(bindAttackBaseDamageRoll(roll, attack));
	EXPECT_EQ(attack.sampledBaseDamage, -1);
	--source.count;
	++roll.attackerId;
	EXPECT_FALSE(bindAttackBaseDamageRoll(roll, attack));
	EXPECT_EQ(attack.sampledBaseDamage, -1);
	--roll.attackerId;
	roll.damage = 21;
	EXPECT_FALSE(bindAttackBaseDamageRoll(roll, attack));
	EXPECT_EQ(attack.sampledBaseDamage, -1);
	roll.damage = 17;
	ASSERT_TRUE(bindAttackBaseDamageRoll(roll, attack));
	EXPECT_EQ(attack.sampledBaseDamage, 17);
	auto retaliation = attack.reverse();
	EXPECT_EQ(retaliation.sampledBaseDamage, -1);
	EXPECT_FALSE(bindAttackBaseDamageRoll(roll, retaliation));
}
TEST(AttackBaseDamageRoll, SampledBaseDoesNotReapplyCountLeadershipOrBless)
{
	DamageAttackInfo payload;
	payload.leadershipEfficiency = 0.25;
	const auto facts = rollFacts();
	EXPECT_EQ(nativeDamage::calculate(payload, facts).damage.min, 102);
	payload.sampledBaseDamage = 37;
	EXPECT_EQ(nativeDamage::calculate(payload, facts).damage.min, 37);
	EXPECT_EQ(nativeDamage::calculate(payload, facts).damage.max, 37);
	payload.sampledBaseDamage = -2;
	EXPECT_THROW(nativeDamage::calculate(payload, facts), std::invalid_argument);
}
TEST(AttackBaseDamageRoll, EachRecipientAppliesItsOwnDefenseWithoutAnotherRandomDraw)
{
	NiceMock<RollUnit> source, target;
	RollCallback callback;
	callback.range = {100, 200};
	StrictMock<vstd::RNGMock> rng;
	EXPECT_CALL(rng, nextInt64(100, 200)).Times(10).WillRepeatedly(Return(150));
	BattleAttackInfo attack(&source, &target, 0, true);
	const auto roll = sampleAttackBaseDamageRoll(callback, attack, rng);
	ASSERT_TRUE(bindAttackBaseDamageRoll(roll, attack));
	DamageAttackInfo payload;
	payload.sampledBaseDamage = attack.sampledBaseDamage;
	payload.physicalDamageReductionCapPercent = 75;
	payload.defenseFactorPerPoint = 0.025;
	payload.defenseFactorCap = 0.7;
	auto facts = rollFacts();
	facts.attacker.bonuses.reset();
	const auto first = nativeDamage::calculate(payload, facts).damage;
	EXPECT_EQ(first.min, 150);
	EXPECT_EQ(first.min, first.max);
	EXPECT_EQ(callback.getBattle()->getActualDamage(first, source.count, rng), 150);
	payload.intrinsicPhysicalDamageReductionPercent = 50;
	facts.defender.defense = 20;
	const auto second = nativeDamage::calculate(payload, facts).damage;
	EXPECT_EQ(second.min, 37);
	EXPECT_EQ(second.min, second.max);
	EXPECT_EQ(callback.getBattle()->getActualDamage(second, source.count, rng), 37);
}
