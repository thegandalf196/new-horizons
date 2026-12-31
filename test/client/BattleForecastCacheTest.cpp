/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../server/battles/EngagementForecastFixture.h"

#include "../../client/battle/BattleForecastCache.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/spells/CSpell.h"

/// The hover forecast cache gives the last forecast again only for the same query with no game
/// state change between: every pack applied, whatever unit or state it touches, computes anew.
class BattleForecastCacheTest : public engagementTest::EngagementForecastFixture
{
protected:
	CStack * attacker = nullptr;
	CStack * defender = nullptr;
	CStack * bystander = nullptr;

	void begin()
	{
		startGame();
		startBattle();
		beginCombat();
		attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 20);
		defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		bystander = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), BattleHex(12, 9), 5);
		ASSERT_TRUE(attacker && defender && bystander);
		calm(attacker, defender);
	}

	battle::engagement::Forecast hover(BattleHex from = BattleHex::INVALID)
	{
		const CPlayerBattleCallback view(battle(), PlayerColor(0));
		BattleAttackInfo hit(attacker, defender, 0, false);
		hit.attackerPos = from.isValid() ? from : attacker->getPosition();
		return battleForecastCache::melee(view, hit, defender->getPosition());
	}

	/// How many forecasts `act` computed.
	template<typename Act>
	int64_t computedBy(Act && act)
	{
		const auto before = battleForecastCache::computed();
		act();
		return battleForecastCache::computed() - before;
	}
};

TEST_F(BattleForecastCacheTest, TheSameQueryTwiceComputesOnce)
{
	begin();
	EXPECT_EQ(computedBy([&] { hover(); hover(); }), 1);
	const CPlayerBattleCallback view(battle(), PlayerColor(1));
	auto * archer = bystander;
	EXPECT_EQ(computedBy([&]
	{
		battleForecastCache::volley(view, *archer, *attacker);
		battleForecastCache::volley(view, *archer, *attacker);
		battleForecastCache::skirmish(view, *archer, *attacker, {BattleHex(11, 9), 1});
		battleForecastCache::skirmish(view, *archer, *attacker, {BattleHex(11, 9), 1});
	}), 2);
}

TEST_F(BattleForecastCacheTest, ADifferentQueryComputesAnew)
{
	begin();
	hover();
	EXPECT_EQ(computedBy([&] { hover(BattleHex(5, 4)); }), 1) << "another hex to attack from";
	EXPECT_EQ(computedBy([&] { hover(); }), 1) << "only the last query is kept";
	const CPlayerBattleCallback other(battle(), PlayerColor(1));
	BattleAttackInfo hit(attacker, defender, 0, false);
	hit.attackerPos = attacker->getPosition();
	EXPECT_EQ(computedBy([&] { battleForecastCache::melee(other, hit, defender->getPosition()); }), 1) << "another viewer";
	EXPECT_EQ(computedBy([&] { battleForecastCache::melee(other, hit, BattleHex(7, 5)); }), 1) << "another aim";
}

TEST_F(BattleForecastCacheTest, DamagingAUnitComputesAnew)
{
	begin();
	const auto before = hover();
	EXPECT_EQ(computedBy([&] { spend(defender, [](battle::CUnitState & state) { int64_t amount = state.getMaxHealth() * 15; state.damage(amount); }); }), 0);
	battle::engagement::Forecast after;
	EXPECT_EQ(computedBy([&] { after = hover(); }), 1);
	EXPECT_LT(after.taken.damage.max, before.taken.damage.max) << "the answer of fewer Swordsmen, not the remembered one";
}

TEST_F(BattleForecastCacheTest, ASpellComputesAnew)
{
	begin();
	hover();
	SetStackEffect blessed;
	blessed.battleID = BattleID(0);
	Bonus bless(BonusDuration::N_TURNS, BonusType::ALWAYS_MAXIMUM_DAMAGE, BonusSource::SPELL_EFFECT, 0,
		BonusSourceID(SpellID(SpellID::BLESS)));
	bless.turnsRemain = 1;
	blessed.toAdd.emplace_back(attacker->unitId(), std::vector<Bonus>{bless});
	gameHandler->sendAndApply(blessed);
	battle::engagement::Forecast after;
	EXPECT_EQ(computedBy([&] { after = hover(); }), 1);
	EXPECT_EQ(after.dealt.damage.min, after.dealt.damage.max) << "the blessed Swordsmen always strike their most";
}

TEST_F(BattleForecastCacheTest, AnotherUnitMovingComputesAnew)
{
	begin();
	hover();
	BattleStackMoved move;
	move.battleID = BattleID(0);
	move.stack = bystander->unitId();
	move.teleporting = true;
	move.tilesToMove.insert(BattleHex(12, 7));
	gameHandler->sendAndApply(move);
	EXPECT_EQ(computedBy([&] { hover(); }), 1);
}

TEST_F(BattleForecastCacheTest, ANewRoundComputesAnew)
{
	begin();
	hover();
	BattleNextRound round;
	round.battleID = BattleID(0);
	gameHandler->sendAndApply(round);
	EXPECT_EQ(computedBy([&] { hover(); }), 1);
}

TEST_F(BattleForecastCacheTest, AHeroOrderComputesAnew)
{
	begin();
	hover();
	// Issued through the server like a player's: the Order state reaches the battle as a pack.
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK)));
	ASSERT_TRUE(battle()->battleGetHeroOrderState(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(computedBy([&] { hover(); }), 1);
}
