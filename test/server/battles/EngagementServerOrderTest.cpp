/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"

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

TEST_F(EngagementServerOrderTest, ABerserkHypnotizedStackStrikesWithItsOwnHerosGrantedAttack)
{
	startGame();
	// The defending hero grants its Swordsmen a second attack; the attacking hero grants nothing.
	defenderSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::HERO_GRANTS_ATTACKS,
		BonusSource::OTHER, 1, BonusSourceID(), BonusSubtypeID(creatureByName("core:swordsman"))));
	startBattle();
	BattleUnitsChanged clear;
	clear.battleID = BattleID(0);
	for(const auto * unit : battle()->battleGetAllUnits(false))
		clear.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
	gameHandler->sendAndApply(clear);
	// The defender's Swordsmen, Hypnotized by the attacker and in Berserk, strike the stack beside them.
	auto * berserker = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	auto * target = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(5, 5), 200);
	ASSERT_TRUE(berserker && target);
	calm(target, berserker);
	grant(berserker, BonusType::HYPNOTIZED);
	berserker->addNewBonus(std::make_shared<Bonus>(BonusDuration::UNTIL_OWN_ATTACK,
		BonusType::ATTACKS_NEAREST_CREATURE, BonusSource::SPELL_EFFECT, 0, BonusSourceID(SpellID(SpellID::BERSERK))));
	grant(berserker, BonusType::STACKS_INITIATIVE_BASE, 1000);
	ASSERT_EQ(battle()->playerToSide(battle()->battleGetActionController(berserker)), BattleSide::ATTACKER);
	// Counted for the stack's own side, the description plans the granted blow too: by default,
	// as the forecast asks, and in the AI's count, which its threat forecasts use.
	EXPECT_EQ(battle::engagement::blowSide(*battle(), *berserker), BattleSide::DEFENDER);
	EXPECT_EQ(battle::engagement::meleeEngagement(*battle(), *berserker, *target, {berserker->getPosition()},
		BattleSide::DEFENDER).blows.size(), 3u);
	EXPECT_EQ(battle::engagement::meleeEngagement(*battle(), *berserker, *target, {berserker->getPosition()}).blows.size(), 3u);
	const CPlayerBattleCallback view(battle(), PlayerColor(1));
	EXPECT_EQ(horizonsBattleForecast::strikeCount(view, *berserker, false), 2);
	server.attacks.clear();
	beginCombat();
	// Berserk acts for the side that owns the stack, so its hero's granted attack is struck:
	// blow, answer, blow.
	const auto b = berserker->unitId();
	const auto t = target->unitId();
	EXPECT_EQ(struck(), (std::vector<engagementTest::StruckBlow>{{b, t, false}, {t, b, true}, {b, t, false}}));
}
