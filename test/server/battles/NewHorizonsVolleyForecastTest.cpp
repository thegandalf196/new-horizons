/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

namespace
{
class NewHorizonsVolleyForecastTest : public BattleTestFixture
{
protected:
	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	/// Shoots once and returns the damage the target took, from the attack packets.
	int64_t volley(const CStack * shooter, const CStack * target)
	{
		server.attacks.clear();
		EXPECT_TRUE(shoot(shooter, target));
		int64_t dealt = 0;
		for(const auto & attack : server.attacks)
			for(const auto & hit : attack.bsa)
				if(hit.stackAttacked == target->unitId())
					dealt += hit.damageAmount;
		return dealt;
	}

	bool shoot(const CStack * shooter, const CStack * target)
	{
		battle()->activeStack = shooter->unitId();
		return gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->sideToPlayer(shooter->unitSide()), BattleAction::makeShotAttack(shooter, target));
	}
};
}

TEST_F(NewHorizonsVolleyForecastTest, MarksmenVolleyDealsTheForecastTotalOverBothShots)
{
	startGame();
	startBattle();
	auto * marksmen = addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(2, 5), 20);
	auto * pikemen = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(14, 5), 60);
	forceMaximumDamage(marksmen);
	beginCombat();

	const auto oneShot = battle()->battleEstimateDamage(BattleAttackInfo(marksmen, pikemen, 0, true));
	ASSERT_EQ(battle::engagement::volleyShots(*battle(), *marksmen), 2) << "Marksmen shoot twice";
	const auto total = battle::engagement::estimateVolley(*battle(), *marksmen, *pikemen, nullptr);
	const auto countBefore = pikemen->getCount();
	const auto healthBefore = pikemen->getAvailableHealth();
	const auto dealt = volley(marksmen, pikemen);
	EXPECT_EQ(server.attacks.size(), 2u) << "each shot is its own attack and its own log line";
	EXPECT_EQ(dealt, healthBefore - pikemen->getAvailableHealth());
	EXPECT_EQ(dealt, total.damage.max);
	EXPECT_EQ(dealt, oneShot.damage.max * 2);
	EXPECT_EQ(countBefore - pikemen->getCount(), total.kills.max);
}

TEST_F(NewHorizonsVolleyForecastTest, VolleyForecastStopsAtWhatTheTargetHasLeft)
{
	startGame();
	startBattle();
	auto * marksmen = addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(2, 5), 40);
	auto * pikemen = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(14, 5), 3);
	forceMaximumDamage(marksmen);
	beginCombat();

	const auto oneShot = battle()->battleEstimateDamage(BattleAttackInfo(marksmen, pikemen, 0, true));
	ASSERT_GE(oneShot.damage.max, pikemen->getAvailableHealth()) << "the first shot destroys the target";
	const auto total = battle::engagement::estimateVolley(*battle(), *marksmen, *pikemen, nullptr);
	const auto healthBefore = pikemen->getAvailableHealth();
	EXPECT_EQ(total.damage.max, healthBefore);
	EXPECT_EQ(total.kills.max, 3);
	EXPECT_EQ(volley(marksmen, pikemen), healthBefore);
	EXPECT_EQ(server.attacks.size(), 1u) << "no second shot follows a destroyed target";
}
