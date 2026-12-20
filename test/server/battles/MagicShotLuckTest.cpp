/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#include "StdInc.h"
#include "MagicShotBattleFixture.h"
#include "../../../lib/LeadershipMode.h"
#include "../../../lib/StartInfo.h"

class MagicShotLuckTest : public MagicShotBattleFixture, public testing::WithParamInterface<bool>
{
protected:
	void configureWorldInitialization(StartInfo & info, GameRandomizer & randomizer) const override
	{
		MagicShotBattleFixture::configureWorldInitialization(info, randomizer);
		// A fractional stack efficiency would round the two damage paths independently.
		info.extraOptionsInfo.leadershipMode = LeadershipMode::NO;
	}

	void checkDouble(bool perfect)
	{
		const BattleAttackInfo attack(shooter, victim, 0, true);
		ASSERT_TRUE(attack.magicShot);
		ASSERT_FALSE(attack.physicalDamage);
		EXPECT_EQ(battle()->battleCanTriggerPerfectFortune(attack), perfect);
		ASSERT_DOUBLE_EQ(battle()->battleLeadershipReadout(shooter).efficiency, 1.0);
		const auto ordinary = battle()->calculateDmgRange(attack).damage;
		ASSERT_EQ(ordinary.min, ordinary.max);
		ASSERT_GT(ordinary.min, 0);
		const auto forecast = battle()->battleExpectedLuckDamage(attack);
		// Luck doubles before rounding, so the doubled shot may differ from twice the rounded one by one.
		EXPECT_LE(std::abs(forecast - 2 * ordinary.max), 1);
		const auto before = victim->getAvailableHealth();
		ASSERT_NO_FATAL_FAILURE(shootOnce());
		const auto & packet = server.attacks.back();
		EXPECT_EQ(packet.spellLike(), GetParam());
		EXPECT_TRUE(packet.lucky());
		EXPECT_EQ(packet.perfectFortuneState.has_value(), perfect);
		EXPECT_NO_THROW(packet.validatePerfectFortuneMarker());
		EXPECT_EQ(before - victim->getAvailableHealth(), forecast);
		EXPECT_EQ(packet.bsa.front().damageAmount, forecast);
	}
};

TEST_P(MagicShotLuckTest, AMagicShotRollsLuckAndALuckyShotIsDoubled)
{
	rollChance = 100;
	startGame();
	ASSERT_NO_FATAL_FAILURE(prepareLuck(false));
	ASSERT_NO_FATAL_FAILURE(startShots(GetParam()));
	ASSERT_GT(battle()->battleGetAttackLuck(shooter, victim, true), 0);
	ASSERT_NO_FATAL_FAILURE(checkDouble(false));
}

TEST_P(MagicShotLuckTest, PerfectFortuneForecastMatchesTheValidatedShot)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(prepareLuck(true));
	ASSERT_NO_FATAL_FAILURE(startShots(GetParam()));
	ASSERT_TRUE(battle()->getPerfectFortuneState(BattleSide::ATTACKER).available());
	ASSERT_NO_FATAL_FAILURE(checkDouble(true));
	ASSERT_TRUE(server.attacks.back().perfectFortuneState);
	EXPECT_TRUE(server.attacks.back().perfectFortuneState->used);
	EXPECT_TRUE(battle()->getPerfectFortuneState(BattleSide::ATTACKER).used);
}

TEST_P(MagicShotLuckTest, ABearersFirstShotOfARoundKeepsSerendipityValid)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(prepareLuck(false));
	ASSERT_NO_FATAL_FAILURE(startShots(GetParam()));
	const auto before = battle()->getLuckSerendipityState(BattleSide::ATTACKER);
	ASSERT_TRUE(before.enabled);
	ASSERT_EQ(before.round, 1);
	ASSERT_FALSE(before.firstAttackUsed);
	ASSERT_NO_FATAL_FAILURE(shootOnce());
	const auto & packet = server.attacks.back();
	ASSERT_TRUE(packet.luckSerendipityState);
	EXPECT_NO_THROW(packet.validateLuckSerendipityMarker());
	EXPECT_TRUE(packet.luckSerendipityState->firstAttackUsed);
	EXPECT_FALSE(packet.lucky());
	EXPECT_EQ(packet.spellLike(), GetParam());
	EXPECT_TRUE(battle()->getLuckSerendipityState(BattleSide::ATTACKER).firstAttackUsed);
}

INSTANTIATE_TEST_SUITE_P(DirectAndCloud, MagicShotLuckTest, testing::Bool());
