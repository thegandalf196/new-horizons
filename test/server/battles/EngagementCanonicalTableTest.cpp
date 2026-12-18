/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

/// Canonical attacks whose forecast ends are read from the packets the server sends when each
/// side strikes at one end of its damage, and the forecast each player is shown for them.
class EngagementCanonicalTableTest : public engagementTest::EngagementForecastFixture
{
protected:
	struct Row
	{
		const char * attacker;
		const char * defender;
		int attackers;
		int defenders;
		bool ranged = false;
	};

	/// What the server's packets of one attack did to the two stacks.
	struct Served
	{
		int64_t dealt = 0;
		int64_t killed = 0;
		int64_t taken = 0;
		int64_t lost = 0;
	};

	std::pair<CStack *, CStack *> place(const Row & row)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(row.attacker), BattleHex(row.ranged ? 2 : 5, 5),
			row.attackers);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName(row.defender), BattleHex(row.ranged ? 12 : 6, 5),
			row.defenders);
		if(attacker && defender)
			calm(attacker, defender);
		return {attacker, defender};
	}

	/// The attack resolved by the server with the attacker's blows at the top of their range
	/// and the defender's at the bottom, or the other way round.
	Served serve(const Row & row, bool attackerHigh)
	{
		Served result;
		auto [attacker, defender] = place(row);
		if(!attacker || !defender)
		{
			ADD_FAILURE() << "placing " << row.attacker << " and " << row.defender;
			return result;
		}
		for(auto * stack : {attacker, defender})
		{
			const bool high = (stack == attacker) == attackerHigh;
			stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
				high ? BonusType::ALWAYS_MAXIMUM_DAMAGE : BonusType::ALWAYS_MINIMUM_DAMAGE, BonusSource::OTHER, 0, BonusSourceID()));
		}
		server.attacks.clear();
		EXPECT_TRUE(row.ranged ? shoot(attacker, defender) : attack(attacker, defender->getPosition()));
		for(const auto & made : server.attacks)
			for(const auto & hit : made.bsa)
			{
				if(made.stackAttacking == attacker->unitId() && hit.stackAttacked == defender->unitId())
				{
					result.dealt += hit.damageAmount;
					result.killed += hit.killedAmount;
				}
				else if(made.stackAttacking == defender->unitId() && hit.stackAttacked == attacker->unitId())
				{
					result.taken += hit.damageAmount;
					result.lost += hit.killedAmount;
				}
			}
		remove(attacker, defender);
		return result;
	}

	/// The forecast `callback` shows for the row's attack, as the battle interface asks for it.
	static battle::engagement::Forecast shown(const CBattleInfoCallback & callback, const Row & row, const CStack * attacker,
		const CStack * defender)
	{
		if(row.ranged)
			return battle::engagement::estimateVolley(callback, *attacker, *defender);
		BattleAttackInfo hit(attacker, defender, 0, false);
		hit.attackerPos = attacker->getPosition();
		return battle::engagement::estimateMelee(callback, hit);
	}
};

TEST_F(EngagementCanonicalTableTest, ForecastEndsAreWhatTheServerResolvesAtEachEnd)
{
	startGame();
	startBattle();
	beginCombat();
	// Neither side's blows send anything back, so each end of the range is one end of the rolls.
	const std::array rows{
		Row{"core:swordsman", "core:swordsman", 20, 20},
		Row{"core:crusader", "core:pikeman", 15, 40},
		Row{"core:swordsman", "core:royalGriffin", 20, 15},
		Row{"core:hobgoblinWolfRider", "core:gnoll", 20, 40},
		Row{"core:pikeman", "core:crusader", 40, 10},
		Row{"core:marksman", "core:archer", 15, 30, true},
		Row{"core:grandElf", "core:swordsman", 10, 30, true},
	};
	for(const auto & row : rows)
	{
		SCOPED_TRACE(testing::Message() << row.attacker << " " << row.attackers << " on " << row.defender << " " << row.defenders);
		const auto low = serve(row, false);
		const auto high = serve(row, true);
		ASSERT_GT(low.taken + high.taken + (row.ranged ? 1 : 0), 0) << "the row has an answer";
		auto [attacker, defender] = place(row);
		ASSERT_TRUE(attacker && defender);
		const auto full = shown(*battle(), row, attacker, defender);
		ASSERT_TRUE(full.spanned) << full.unspanned;
		EXPECT_EQ(full.dealt.damage.min, low.dealt);
		EXPECT_EQ(full.dealt.damage.max, high.dealt);
		EXPECT_EQ(full.dealt.kills.min, low.killed);
		EXPECT_EQ(full.dealt.kills.max, high.killed);
		EXPECT_EQ(full.taken.damage.min, high.taken);
		EXPECT_EQ(full.taken.damage.max, low.taken);
		EXPECT_EQ(full.taken.kills.min, high.lost);
		EXPECT_EQ(full.taken.kills.max, low.lost);
		// Each player is shown the same forecast through its own callback.
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			SCOPED_TRACE(testing::Message() << "player " << player.getNum());
			const CPlayerBattleCallback view(battle(), player);
			const auto seen = shown(view, row, attacker, defender);
			EXPECT_EQ(seen.spanned, full.spanned);
			for(const auto & [a, b] : {std::pair{seen.dealt.damage, full.dealt.damage}, std::pair{seen.dealt.kills, full.dealt.kills},
				std::pair{seen.taken.damage, full.taken.damage}, std::pair{seen.taken.kills, full.taken.kills}})
			{
				EXPECT_EQ(a.min, b.min);
				EXPECT_EQ(a.max, b.max);
			}
		}
		remove(attacker, defender);
	}
}
