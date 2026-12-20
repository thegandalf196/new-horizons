/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../server/battles/NewHorizonsMaintenanceFixture.h"
#include "../mock/mock_vstd_RNG.h"
#include "../../lib/battle/AttackBaseDamageRoll.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/bonuses/BonusCustomTypes.h"

class AttackBaseDamageRangeTest : public NewHorizonsMaintenanceFixture
{
protected:
	void setup()
	{
		ASSERT_NO_FATAL_FAILURE(prepare("core:aenain"));
		actor = addStack(BattleSide::ATTACKER, creatureByName("core:airElemental"), BattleHex(4, 5), 50);
		ASSERT_NE(actor, nullptr);
	}
};

TEST_F(AttackBaseDamageRangeTest, SourceRangeIgnoresTargetDefenseAndDoesNotMutateEitherUnit)
{
	ASSERT_NO_FATAL_FAILURE(setup());
	BattleAttackInfo info(actor, victim, 0, true);
	const auto attackerBefore = actor->acquireState()->save();
	const auto targetBefore = victim->acquireState()->save();
	const auto source = battle()->battleAttackBaseDamageRange(info);
	EXPECT_GE(source.min, 0);
	EXPECT_GT(source.max, source.min);
	EXPECT_EQ(actor->acquireState()->save(), attackerBefore);
	EXPECT_EQ(victim->acquireState()->save(), targetBefore);
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::PRIMARY_SKILL, BonusSource::OTHER, 100, BonusSourceID(), BonusSubtypeID(PrimarySkill::DEFENSE)));
	const auto protectedSource = battle()->battleAttackBaseDamageRange(info);
	EXPECT_EQ(protectedSource.min, source.min);
	EXPECT_EQ(protectedSource.max, source.max);
}
TEST_F(AttackBaseDamageRangeTest, OneSharedRollKeepsPerTargetMitigationAndReadOnlyForecasts)
{
	ASSERT_NO_FATAL_FAILURE(setup());
	BattleAttackInfo info(actor, victim, 0, true);
	const auto range = battle()->battleAttackBaseDamageRange(info);
	const auto midpoint = range.min + (range.max - range.min) / 2;
	testing::StrictMock<vstd::RNGMock> rng;
	EXPECT_CALL(rng, nextInt64(range.min, range.max)).Times(10).WillRepeatedly(testing::Return(midpoint));
	const auto roll = sampleAttackBaseDamageRoll(*battle(), info, rng);
	ASSERT_TRUE(bindAttackBaseDamageRoll(roll, info));
	const auto before = actor->acquireState()->save();
	const auto ordinary = battle()->calculateDmgRange(info).damage;
	EXPECT_EQ(ordinary.min, ordinary.max);
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, BonusSource::OTHER, 5000, BonusSourceID()));
	const auto protectedHit = battle()->calculateDmgRange(info).damage;
	EXPECT_EQ(protectedHit.min, protectedHit.max);
	EXPECT_LT(protectedHit.min, ordinary.min);
	EXPECT_EQ(actor->acquireState()->save(), before);
	EXPECT_THROW(battle()->battleAttackBaseDamageRange(info), std::invalid_argument);
}
