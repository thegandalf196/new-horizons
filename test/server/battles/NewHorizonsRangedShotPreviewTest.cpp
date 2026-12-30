/*
 * NewHorizonsRangedShotPreviewTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../PerkTestSetup.h"
#include "HeroCommandFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/BattleRangedShotPreview.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/NewHorizonsArchery.h"
#include "../../../lib/battle/ShootingRange.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/modding/CModHandler.h"

namespace newHorizonsRangedShotPreviewTest
{

namespace
{
using Preview = battle::RangedShotPreview;

CreatureID creature(const char * identifier)
{
	return CreatureID(CreatureID::decode(identifier));
}

/// One battle, one single-hex shooter of Range 8 (full strength up to 4) on the left, every target
/// on the same row, so that the distance is the column difference.
class NewHorizonsRangedShotPreviewTest : public HeroCommandFixture
{
protected:
	static constexpr int ROW = 5;
	static constexpr int SHOOTER_COLUMN = 3;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the activated New Horizons preset";
	}

	static BattleHex hex(int column)
	{
		return BattleHex(column, ROW);
	}

	void grant(CStack * stack, BonusType type, int value)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, value,
			BonusSourceID()));
	}

	CStack * addShooter()
	{
		auto * shooter = addStack(BattleSide::ATTACKER, creature("core:angel"), hex(SHOOTER_COLUMN), 4);
		grant(shooter, BonusType::SHOOTER, 1);
		grant(shooter, BonusType::SHOTS, 12);
		grant(shooter, BonusType::LIMITED_SHOOTING_RANGE, 8);
		forceMaximumDamage(shooter);
		return shooter;
	}

	CStack * addTarget(int column)
	{
		auto * target = addStack(BattleSide::DEFENDER, creature("core:angel"), hex(column), 100);
		blockRetaliation(target);
		return target;
	}

	Preview preview(const CStack * shooter, BattleHex origin, BattleHex target) const
	{
		return battle()->battleRangedShotPreview(*shooter, origin, target);
	}

	/// The damage pipeline's answer for a shot from `origin`, on a detached copy of the shooter.
	int64_t shotDamage(const CStack * shooter, BattleHex origin, const CStack * target) const
	{
		const auto state = shooter->acquireState();
		state->setPosition(origin);
		BattleAttackInfo shot(state.get(), target, 0, true);
		shot.attackerPos = origin;
		return battle()->calculateDmgRange(shot).damage.max;
	}

	void acquirePointBlank()
	{
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(std::string(newHorizonsArchery::SKILL))),
			MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		const auto lookup = [this](const std::string & id) { return attackerSideHero->getPerkSkillRank(id); };
		for(uint64_t offerSeed = 0; offerSeed < perkTestSetup::seedLimit(attackerSideHero->getPerkState(), 4096); ++offerSeed)
		{
			const auto offers = perkTestSetup::forSkill(attackerSideHero->getPerkState(), newHorizonsArchery::SKILL,
				lookup, offerSeed, attackerSideHero->getPerkOfferWeightContext());
			for(size_t index = 0; index < offers.size(); ++index)
				if(offers[index].selection.skillId == newHorizonsArchery::SKILL
					&& offers[index].selection.perkId == newHorizonsArchery::POINT_BLANK_SHOT)
				{
					gameHandler->levelUpHero(attackerSideHero, offers, index, offerSeed);
					ASSERT_TRUE(newHorizonsArchery::hasPointBlankShot(attackerSideHero));
					return;
				}
		}
		FAIL() << "No canonical Point-Blank Shot offer";
	}
};
}

TEST_F(NewHorizonsRangedShotPreviewTest, EmptyHexesFollowRangeAndPenaltyDistance)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	startBattle();
	const auto * shooter = addShooter();
	const auto origin = shooter->getPosition();
	EXPECT_EQ(battle()->battleShootingRange(shooter), (battle::ShootingRange{8, 4}));
	EXPECT_EQ(preview(shooter, origin, hex(SHOOTER_COLUMN + 4)), Preview::FULL);
	EXPECT_EQ(preview(shooter, origin, hex(SHOOTER_COLUMN + 5)), Preview::REDUCED);
	EXPECT_EQ(preview(shooter, origin, hex(SHOOTER_COLUMN + 8)), Preview::REDUCED);
	EXPECT_EQ(preview(shooter, origin, hex(SHOOTER_COLUMN + 9)), Preview::IMPOSSIBLE);
	// An empty hex next to the shooter holds an engaging enemy: an ordinary shooter cannot shoot it.
	EXPECT_EQ(preview(shooter, origin, hex(SHOOTER_COLUMN + 1)), Preview::IMPOSSIBLE);
	EXPECT_EQ(preview(shooter, origin, origin), Preview::IMPOSSIBLE);
	// Previewing never moves the shooter.
	EXPECT_EQ(shooter->getPosition(), origin);
}

TEST_F(NewHorizonsRangedShotPreviewTest, ReducedAgreesWithTheDamagePipelineHalving)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	startBattle();
	const auto * shooter = addShooter();
	const auto * near = addTarget(SHOOTER_COLUMN + 4);
	const auto * far = addStack(BattleSide::DEFENDER, creature("core:angel"), BattleHex(SHOOTER_COLUMN + 7, ROW + 2), 100);
	const auto origin = shooter->getPosition();
	ASSERT_EQ(preview(shooter, origin, near->getPosition()), Preview::FULL);
	ASSERT_EQ(preview(shooter, origin, far->getPosition()), Preview::REDUCED);
	const auto full = shotDamage(shooter, origin, near);
	const auto reduced = shotDamage(shooter, origin, far);
	EXPECT_NEAR(static_cast<double>(reduced) * 2, static_cast<double>(full), 2.0);
	// From a hypothetical origin within full strength of the far target, both agree it is full.
	const auto closer = BattleHex(SHOOTER_COLUMN + 4, ROW + 2);
	ASSERT_EQ(preview(shooter, closer, far->getPosition()), Preview::FULL);
	EXPECT_EQ(shotDamage(shooter, closer, far), full);
	// A hostile unit beyond Range is impossible from here, and reachable from a nearer origin.
	const auto * beyond = addTarget(SHOOTER_COLUMN + 10);
	EXPECT_EQ(preview(shooter, origin, beyond->getPosition()), Preview::IMPOSSIBLE);
	EXPECT_FALSE(battle()->battleCanShoot(shooter, beyond->getPosition()));
	EXPECT_EQ(preview(shooter, BattleHex(SHOOTER_COLUMN + 4, ROW - 2), beyond->getPosition()), Preview::REDUCED);
	// Next to the near enemy the shooter is engaged, so nothing beyond it can be shot from there.
	EXPECT_EQ(preview(shooter, hex(SHOOTER_COLUMN + 3), beyond->getPosition()), Preview::IMPOSSIBLE);
}

TEST_F(NewHorizonsRangedShotPreviewTest, HypotheticalOriginNextToAnEnemyEngagesTheShooter)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	startBattle();
	const auto * shooter = addShooter();
	const auto * adjacentEnemy = addTarget(SHOOTER_COLUMN + 6);
	const auto * otherEnemy = addStack(BattleSide::DEFENDER, creature("core:angel"), BattleHex(SHOOTER_COLUMN + 3, ROW + 2), 100);
	const auto here = shooter->getPosition();
	ASSERT_EQ(preview(shooter, here, otherEnemy->getPosition()), Preview::FULL);
	const auto engaged = hex(SHOOTER_COLUMN + 5);
	EXPECT_EQ(preview(shooter, engaged, adjacentEnemy->getPosition()), Preview::IMPOSSIBLE);
	EXPECT_EQ(preview(shooter, engaged, otherEnemy->getPosition()), Preview::IMPOSSIBLE);
	EXPECT_EQ(preview(shooter, engaged, hex(SHOOTER_COLUMN + 2)), Preview::IMPOSSIBLE);
	// A hypothetical origin next to the shooter's own current hexes is not engaged by itself.
	EXPECT_EQ(preview(shooter, hex(SHOOTER_COLUMN + 1), otherEnemy->getPosition()), Preview::FULL);
	EXPECT_EQ(shooter->getPosition(), here);
}

TEST_F(NewHorizonsRangedShotPreviewTest, PointBlankShotAllowsOnlyTheAdjacentShotAtFullStrength)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_NO_FATAL_FAILURE(acquirePointBlank());
	startBattle();
	const auto * shooter = addShooter();
	const auto * adjacentEnemy = addTarget(SHOOTER_COLUMN + 6);
	const auto * otherEnemy = addStack(BattleSide::DEFENDER, creature("core:angel"), BattleHex(SHOOTER_COLUMN + 3, ROW + 2), 100);
	const auto engaged = hex(SHOOTER_COLUMN + 5);
	ASSERT_EQ(preview(shooter, engaged, adjacentEnemy->getPosition()), Preview::FULL);
	EXPECT_EQ(preview(shooter, engaged, otherEnemy->getPosition()), Preview::IMPOSSIBLE);
	// The perk removes the adjacent penalty in the damage pipeline too.
	EXPECT_EQ(shotDamage(shooter, engaged, adjacentEnemy), shotDamage(shooter, shooter->getPosition(), otherEnemy));
}

TEST_F(NewHorizonsRangedShotPreviewTest, ShootingRangeStatisticFollowsTheUnit)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	startBattle();
	auto * shooter = addShooter();
	const auto * melee = addTarget(SHOOTER_COLUMN + 6);
	EXPECT_EQ(battle()->battleShootingRange(melee), (battle::ShootingRange{0, 0}));
	EXPECT_EQ(battle::shootingRange(*melee, melee->isShooter()), (battle::ShootingRange{0, 0}));
	EXPECT_EQ(battle::shootingRange(*shooter, true), (battle::ShootingRange{8, 4}));
	grant(shooter, BonusType::NO_DISTANCE_PENALTY, 0);
	EXPECT_EQ(battle()->battleShootingRange(shooter), (battle::ShootingRange{8, 8}));
	EXPECT_EQ(preview(shooter, shooter->getPosition(), hex(SHOOTER_COLUMN + 8)), Preview::FULL);
}
}
