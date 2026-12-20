/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"

#include "../../../lib/CStack.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CBattleInfoCallback.h"
#include "../../../lib/bonuses/Bonus.h"

// With data: two fixture shooters that differ only in which Attack Skill is the
// high one (4 / 16 and 16 / 4), from the creature loader through the battle
// unit to the damage of an attack. With equal skills a swapped or mode-less
// read is invisible; here a swapped read reverses both comparisons and a
// mode-less read (the two bases added together) makes them ties.

class CreatureAttackSkillDamageTest : public BattleTestFixture
{
protected:
	static constexpr int32_t stackCount = 10;

	const CStack * rangedHigh = nullptr;
	const CStack * meleeHigh = nullptr;
	const CStack * target = nullptr;

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		startBattle();
		rangedHigh = addStack(BattleSide::ATTACKER, creatureByName("vcmi-test:testAttackSkillsRangedHigh"), BattleHex(leftHex), stackCount);
		meleeHigh = addStack(BattleSide::ATTACKER, creatureByName("vcmi-test:testAttackSkillsMeleeHigh"), BattleHex(leftHex + GameConstants::BFIELD_WIDTH), stackCount);
		target = addStack(BattleSide::DEFENDER, creatureByName("vcmi-test:testDamageVulnerableBack"), BattleHex(rightHex), stackCount);
		ASSERT_NE(rangedHigh, nullptr);
		ASSERT_NE(meleeHigh, nullptr);
		ASSERT_NE(target, nullptr);
	}

	int64_t damage(const CStack * from, bool shooting, bool retaliation = false) const
	{
		BattleAttackInfo info(from, target, 0, shooting);
		info.retaliation = retaliation;
		const auto estimate = battle()->calculateDmgRange(info);
		EXPECT_EQ(estimate.damage.min, estimate.damage.max);
		return estimate.damage.min;
	}
};

TEST_F(CreatureAttackSkillDamageTest, TheBattleUnitCarriesBothSkills)
{
	EXPECT_EQ(rangedHigh->getAttack(false), 4);
	EXPECT_EQ(rangedHigh->getAttack(true), 16);
	EXPECT_EQ(meleeHigh->getAttack(false), 16);
	EXPECT_EQ(meleeHigh->getAttack(true), 4);
}

TEST_F(CreatureAttackSkillDamageTest, AShotIsResolvedWithTheRangedSkill)
{
	EXPECT_GT(damage(rangedHigh, true), damage(meleeHigh, true));
}

TEST_F(CreatureAttackSkillDamageTest, AMeleeAttackAndARetaliationAreResolvedWithTheMeleeSkill)
{
	EXPECT_LT(damage(rangedHigh, false), damage(meleeHigh, false));
	EXPECT_LT(damage(rangedHigh, false, true), damage(meleeHigh, false, true));
}

TEST_F(CreatureAttackSkillDamageTest, AnUnlimitedAttackBonusRaisesBothSkills)
{
	// With +12 the low ranged skill of one creature equals the high ranged
	// skill of the other, and nothing else differs between the two.
	const_cast<CStack *>(meleeHigh)->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::PRIMARY_SKILL, BonusSource::OTHER,
		12, BonusSourceID(), BonusSubtypeID(PrimarySkill::ATTACK)));
	EXPECT_EQ(meleeHigh->getAttack(false), 28);
	EXPECT_EQ(meleeHigh->getAttack(true), 16);
	EXPECT_EQ(damage(meleeHigh, true), damage(rangedHigh, true));
}
