/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

/// The blows the server strikes, in order, written by hand from the rules rather than read from
/// an engagement description, so that a blow the description left out fails here.
class EngagementServerOrderTest : public engagementTest::EngagementForecastFixture
{
protected:
	std::vector<engagementTest::StruckBlow> struck() const
	{
		std::vector<engagementTest::StruckBlow> result;
		for(const auto & made : server.attacks)
			for(const auto & hit : made.bsa)
				result.push_back({made.stackAttacking, hit.stackAttacked, made.counter()});
		return result;
	}

	void expectMelee(Striker striker, Target target, std::function<std::vector<engagementTest::StruckBlow>(uint32_t, uint32_t)> expected)
	{
		auto [attacker, defender] = deploy(striker, target, 100, 300);
		ASSERT_TRUE(attacker && defender);
		const auto a = attacker->unitId();
		const auto d = defender->unitId();
		server.attacks.clear();
		ASSERT_TRUE(attack(attacker, defender->getPosition()));
		EXPECT_EQ(struck(), expected(a, d));
		remove(attacker, defender);
	}

	void expectVolley(Shooter shooter, Mark mark, std::function<std::vector<engagementTest::StruckBlow>(uint32_t, uint32_t)> expected)
	{
		auto [attacker, defender] = deployVolley(shooter, mark, 100, 300);
		ASSERT_TRUE(attacker && defender);
		const auto a = attacker->unitId();
		const auto d = defender->unitId();
		server.attacks.clear();
		ASSERT_TRUE(shoot(attacker, defender));
		EXPECT_EQ(struck(), expected(a, d));
		remove(attacker, defender);
	}
};

TEST_F(EngagementServerOrderTest, MeleeBlowsAndAnswersComeInTheRulesOrder)
{
	startGame();
	startBattle();
	beginCombat();
	// One blow, then the answer.
	expectMelee(Striker::SINGLE, Target::PLAIN, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}, {d, a, true}}; });
	// A double attacker: blow, answer, blow.
	expectMelee(Striker::DOUBLE, Target::PLAIN, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}, {d, a, true}, {a, d, false}}; });
	// First Strike answers before the first blow and not after it.
	expectMelee(Striker::DOUBLE, Target::FIRST_STRIKE, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{d, a, true}, {a, d, false}, {a, d, false}}; });
	// No answer to an attacker that blocks it, nor from a stack that already answered.
	expectMelee(Striker::NO_RETALIATION, Target::PLAIN, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}}; });
	expectMelee(Striker::DOUBLE, Target::RETALIATED, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}, {a, d, false}}; });
	// Long Reach from two hexes away draws no answer.
	expectMelee(Striker::LONG_REACH, Target::PLAIN, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}}; });
}

TEST_F(EngagementServerOrderTest, VolleyShotsAndAnswersComeInTheRulesOrder)
{
	startGame();
	startBattle();
	beginCombat();
	expectVolley(Shooter::DOUBLE, Mark::PLAIN, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}, {a, d, false}}; });
	// The answer follows the first shot.
	expectVolley(Shooter::DOUBLE, Mark::SHOOTS_BACK, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}, {d, a, true}, {a, d, false}}; });
	// First Strike shoots back before the first shot.
	expectVolley(Shooter::DOUBLE, Mark::SHOOTS_FIRST, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{d, a, true}, {a, d, false}, {a, d, false}}; });
	// The last shot left: one shot, then the answer.
	expectVolley(Shooter::LAST_SHOT, Mark::SHOOTS_BACK, [](uint32_t a, uint32_t d)
		{ return std::vector<engagementTest::StruckBlow>{{a, d, false}, {d, a, true}}; });
}
